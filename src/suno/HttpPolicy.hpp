#pragma once
// HttpPolicy.hpp - the ONE owner of this tree's HTTP request policy.
//
// Before it existed, only DownloadQueue set a transfer timeout, checked write()'s
// return, capped per-item bytes and parsed Retry-After; five other sites sent
// unbounded requests. SunoClient serialises authenticated requests, so one hung
// endpoint wedged the whole signed-in surface. One owner is the fix.
//
// setTransferTimeout is an IDLE/STALL deadline, not a total budget: Qt restarts the
// timer on every chunk, so a slow-but-progressing 200 MB download is safe and a
// 30 s silence is a dead socket. An unset timeout is NOT Qt's 30 s default - it is
// no timeout at all, so every request through here must call the setter.

#include <QByteArray>
#include <QNetworkRequest>
#include <QString>
#include <QtGlobal>

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

class QIODevice;

namespace vc::suno::http {

// transferTimeoutAsDuration is Qt 6.7+, and an unset timeout is no timeout, so
// state the real floor instead of failing silently on an older Qt.
static_assert(QT_VERSION >= QT_VERSION_CHECK(6, 8, 0),
              "vc::suno::http needs Qt >= 6.7 for QNetworkRequest::setTransferTimeout. "
              "Older than that, an unset transfer timeout means NO timeout rather than "
              "Qt's 30000 ms default, so the stall guard this file exists to provide "
              "would be silently absent. Pin find_package(Qt6 6.7 REQUIRED ...).");

/// Named by what the request is, not by which subsystem makes it, so a route
/// moving between services cannot silently change its timeout.
enum class RequestClass {
    /// Credential exchanges (`auth.suno.com` Clerk envelopes).
    Auth,
    /// The captured `/api/*` studio surface: small JSON documents.
    JsonApi,
    /// A clip or track body from a captured media origin.
    MediaDownload,
    /// A multipart POST of a local file to the captured storage origin.
    Upload,
};

/// Stall deadline in ms, NOT a wall-clock budget. Pinned exactly by
/// tests/unit/suno/test_HttpPolicy.cpp.
[[nodiscard]] constexpr int transferTimeoutMs(const RequestClass requestClass) noexcept
{
    switch (requestClass) {
        case RequestClass::Auth:
        case RequestClass::JsonApi:
            // 30 s == QNetworkRequest::DefaultTransferTimeoutConstant. No small
            // JSON reply legitimately exchanges zero bytes for 30 s; this bounds a
            // wedged origin and returns the serialised request slot to the pool.
            return 30'000;
        case RequestClass::MediaDownload:
            // Same 30 s, deliberately identical to
            // DownloadQueue::kDefaultTransferTimeoutMs (a static_assert pins it).
            // Safe for media because the timer restarts on every chunk.
            return 30'000;
        case RequestClass::Upload:
            // 60 s, for the one direction with real silent gaps (TCP back-pressure
            // on a slow uplink). This does NOT bound a trickling upload, which is
            // why the response cap and the write()-return check are mandatory.
            return 60'000;
    }
    return 30'000;
}

/// Ceiling on one response body in bytes. Zero is invalid, never "unlimited".
[[nodiscard]] constexpr qint64 maxResponseBytes(const RequestClass requestClass) noexcept
{
    switch (requestClass) {
        case RequestClass::Auth:
            // 1 MiB for the Clerk envelope: a session list with a JWT per session
            // (~1.5 KB each) is far below this; it caps the reply that gates sign-in.
            return 1LL * 1024 * 1024;
        case RequestClass::JsonApi:
            // 16 MiB. A 50-clip page with aligned lyrics is 1-2 MiB; this leaves an
            // order of magnitude of headroom and still bounds a hostile origin.
            return 16LL * 1024 * 1024;
        case RequestClass::MediaDownload:
            // 256 MiB, same figure as DownloadQueue::kDefaultMaxBytesPerItem (a
            // static_assert pins it). Unused by BodyReader; DownloadQueue streams
            // to a scratch file and enforces it per chunk. The number lives here
            // so it has one home.
            return 256LL * 1024 * 1024;
        case RequestClass::Upload:
            // 1 MiB: the storage POST answers 204 with an empty body, an S3
            // multipart error is short XML.
            return 1LL * 1024 * 1024;
    }
    return 1LL * 1024 * 1024;
}

/// A cap must be positive and fit a 32-bit `qsizetype` (QByteArray's length type
/// on 32-bit builds). A larger cap is rejected, not clamped.
inline constexpr qint64 kMaxSaneByteLimit = 2LL * 1024 * 1024 * 1024;

[[nodiscard]] constexpr bool isUsableByteLimit(const qint64 capBytes) noexcept
{
    return capBytes > 0 && capBytes <= kMaxSaneByteLimit;
}

[[nodiscard]] constexpr std::string_view requestClassName(const RequestClass requestClass) noexcept
{
    switch (requestClass) {
        case RequestClass::Auth: return "Clerk auth";
        case RequestClass::JsonApi: return "studio API";
        case RequestClass::MediaDownload: return "media download";
        case RequestClass::Upload: return "audio upload";
    }
    return "unknown request class";
}

/// Stamp the class's transfer timeout onto a request.
///
/// Deliberately does not touch RedirectPolicyAttribute: the manual-redirect policy
/// exists so each caller can re-validate a redirect against the host allowlist
/// before a cookie or bearer reaches the new host, and that check belongs to the
/// caller. Folding it in here would only look like this function provided it.
void applyRequestPolicy(QNetworkRequest& request, RequestClass requestClass);

/// Named refusals, because "network error" tells a user nothing.
enum class PolicyError {
    None,
    /// More bytes arrived than the class's cap allows. Refused during the read.
    ResponseTooLarge,
    /// The cap itself is unusable (zero, negative, beyond a 32-bit qsizetype).
    InvalidByteLimit,
};

/// `const char*` deliberately: QCOMPARE needs exactly this return type to compare
/// an enum in a test (same reason as vc::suno::toString(DownloadState)).
[[nodiscard]] constexpr const char* toString(const PolicyError error) noexcept
{
    switch (error) {
        case PolicyError::None: return "none";
        case PolicyError::ResponseTooLarge: return "response-too-large";
        case PolicyError::InvalidByteLimit: return "invalid-byte-limit";
    }
    return "unknown";
}

struct PolicyFailure {
    PolicyError error{PolicyError::None};
    RequestClass requestClass{RequestClass::JsonApi};
    /// The limit breached or rejected. Always populated so a diagnostic names a
    /// number.
    qint64 limitBytes{0};
    /// ResponseTooLarge only: the *minimum* bytes observed (`limitBytes + 1`), never
    /// the whole body - the point of stopping is not knowing its size.
    qint64 observedBytes{0};
};

/// User-facing sentence: which request, which limit, and that an overflow count is
/// a lower bound.
[[nodiscard]] std::string describePolicyFailure(const PolicyFailure& failure);

[[nodiscard]] inline QString describePolicyFailureText(const PolicyFailure& failure)
{
    return QString::fromStdString(describePolicyFailure(failure));
}

/// Bounded, incremental body reader.
///
/// `body()` never exceeds `capBytes()`, and refusal happens on the read that
/// crosses the cap rather than after it - a post-hoc readAll().size() check has
/// already allocated, and lets a hostile origin choose your heap size. Each
/// `pump()` reads at most `min(remaining + 1, kProbeChunkBytes)` bytes, so the byte
/// of overflow is detected without being stored.
///
/// `pump()` is idempotent, so a caller can drive it from `readyRead` and abort
/// mid-stream instead of discovering the overrun after the transfer completes.
class BodyReader {
public:
    /// 16 KiB keeps the probe off the large-object heap while amortising a syscall.
    static constexpr qint64 kProbeChunkBytes = 16 * 1024;

    /// A default-constructed reader has `capBytes() == 0` and therefore refuses.
    BodyReader() = default;
    BodyReader(RequestClass requestClass, qint64 capBytes);

    /// Drain what the device currently offers. Success means nothing more is
    /// available right now; call again on the next `readyRead`.
    std::expected<void, PolicyFailure> pump(QIODevice& device);

    /// Sticky refusal, never cleared: after an abort lands in `finished()` the
    /// device reads as drained, and a fresh `pump()` would report success - this
    /// keeps the one diagnostic that matters.
    [[nodiscard]] const std::optional<PolicyFailure>& failure() const { return failure_; }

    [[nodiscard]] const QByteArray& body() const { return body_; }
    [[nodiscard]] qint64 capBytes() const { return capBytes_; }
    [[nodiscard]] RequestClass requestClass() const { return requestClass_; }

private:
    [[nodiscard]] PolicyFailure refuseLimit() const;
    [[nodiscard]] PolicyFailure refuseOverflow() const;

    QByteArray body_;
    RequestClass requestClass_{RequestClass::JsonApi};
    qint64 capBytes_{0};
    std::optional<PolicyFailure> failure_;
};

/// Validated construction: 0, negative or beyond a 32-bit `qsizetype` is an error,
/// never "unlimited", and must be reportable with the number that was wrong.
[[nodiscard]] std::expected<BodyReader, PolicyFailure> makeBodyReader(RequestClass requestClass,
                                                                     qint64 capBytes);

/// Build a reader at the class's cap and drain in one call. For an already-finished
/// reply this is all the bounding left - it stops our retention and names the
/// overflow, but Qt has buffered the transfer. New code should connect `readyRead`
/// to `BodyReader::pump` and abort instead.
[[nodiscard]] std::expected<QByteArray, PolicyFailure> readBodyBounded(QIODevice& device,
                                                                       RequestClass requestClass);

/// RFC 9110 `Retry-After`: delta-seconds or an HTTP-date. `nullopt` means
/// "unparseable, use the backoff ladder". `nowEpochSecs` is injected so the date
/// form is testable.
///
/// A forwarder, not a second implementation: the parsing lives in
/// vc::suno::parseRetryAfter (src/suno/DownloadQueue.cpp) and is exported from
/// suno/DownloadQueue.hpp. Do not paste a third copy here.
///
/// Why not QDateTime::fromString(..., Qt::RFC2822Date): on this Qt it returns an
/// invalid value for `Sun, 06 Nov 1994 08:49:37 GMT` and for the UT/UTC spellings -
/// the IMF-fixdate form RFC 9110 mandates, and the only spelling a real header
/// uses. Numeric offsets do parse correctly (measured: `+0100` -> 784108177), so
/// named zones are the single reason for hand-parsing.
[[nodiscard]] std::optional<std::int64_t> parseRetryAfter(const QByteArray& headerValue,
                                                          std::int64_t nowEpochSecs);

} // namespace vc::suno::http
