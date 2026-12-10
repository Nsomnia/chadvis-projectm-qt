#pragma once
// SunoClient.hpp - thin Suno API surface: rate-limited queue + endpoints.
//
// All auth knowledge lives in suno/auth/. This class only orchestrates: restore
// or migrate credentials on startup (keychain, never TOML), keep a bearer fresh
// (proactive timer + one 401/403 retry), stamp studio-api headers, and back off
// once on a 429/430/5xx instead of reading the error body as the answer.

#include "HttpPolicy.hpp"
#include "MangoLicense.hpp"
#include "SunoAuthFailure.hpp"
#include "SunoEndpoints.hpp"
#include "SunoLyrics.hpp"
#include "SunoModels.hpp"
#include "auth/AuthTypes.hpp"
#include "auth/ClerkAuthClient.hpp"
#include "util/Result.hpp"
#include "util/Signal.hpp"
#include "util/Types.hpp"

#include <QByteArray>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

class QUrl;

namespace vc::suno {

/// 429/430 are the two "too fast" spellings; 5xx is the origin failing. Excludes
/// 408 and every other 4xx — a 400 is this client's bug, and re-sending doubles
/// the server's work.
[[nodiscard]] constexpr bool isTransientHttpFailure(int httpStatus) {
    return httpStatus == 429 || httpStatus == 430 || (httpStatus >= 500 && httpStatus <= 599);
}

/// The whole auth-retry decision, in one place so a test holds the boundary
/// without a live bearer refresh (which needs a Clerk reply no test can fake).
/// 403 is the same condition as 401 (T0215): both clear on a fresh bearer, and
/// the 401-only version signed a user out on a 403.
[[nodiscard]] constexpr bool mayRetryAuthFailure(int httpStatus, bool retryOnUnauthorized,
                                                 bool alreadyRetried, bool hasCredentials) {
    return isAuthFailure(httpStatus) && retryOnUnauthorized && !alreadyRetried && hasCredentials;
}

/// The same decision for a 429/430/5xx. `retryOnUnauthorized` is the caller's
/// single "may be re-sent" flag: mutations pass false, so a non-idempotent POST
/// is never doubled by a 5xx.
[[nodiscard]] constexpr bool mayRetryTransientFailure(int httpStatus, bool retryOnUnauthorized,
                                                      bool alreadyRetried) {
    return isTransientHttpFailure(httpStatus) && retryOnUnauthorized && !alreadyRetried;
}

/// Delay before re-sending a 429/430/5xx: the origin's `Retry-After`
/// (delta-seconds or HTTP-date) clamped to [kMinRetryAfterMs, kMaxRetryAfterMs],
/// else a fixed floor. `nowEpochSecs` is injected so the date form is testable.
[[nodiscard]] std::int64_t transientRetryDelayMs(const QByteArray& retryAfterHeader,
                                                 std::int64_t nowEpochSecs);

namespace auth {
class CredentialStore;
}

/// Serializes blocking credential-store operations on one private QThread owned
/// by SunoClient. Restore requests are coalesced; completions hop back to the
/// caller's thread. Public as an injectable test seam: proves the backend runs
/// off-thread and the GUI hop is queued without touching the real keychain.
class CredentialStoreWorker final {
public:
    enum class Operation {
        Restore,
        Store,
        Remove,
    };

    struct Request {
        Operation operation = Operation::Restore;
        QString key;
        QString secret;

        bool loadBearer = false;
        bool migrateLegacy = false;
        QString legacyCredential;
        bool legacyWasCookie = true;
    };

    struct Outcome {
        std::optional<QString> cookie;
        std::optional<QString> bearer;
        bool migratedLegacy = false;
        bool legacyMigrationFailed = false;
        bool legacyWasCookie = true;
        bool restoreDiscarded = false;
        bool reusedResult = false;
    };

    using Backend = std::function<Outcome(Request)>;
    using Completion = std::function<void(Outcome)>;

    CredentialStoreWorker(QObject* guiReceiver, Backend backend);
    ~CredentialStoreWorker();
    CredentialStoreWorker(const CredentialStoreWorker&) = delete;
    CredentialStoreWorker& operator=(const CredentialStoreWorker&) = delete;

    /// Returns true only when this call started the sole in-flight restore.
    /// Concurrent requests return false and reuse that restore.
    [[nodiscard]] bool requestRestore(Request request, Completion completion);

    /// Asynchronously upsert / remove a record. Operations are serialized with
    /// restore reads and never execute on guiReceiver's thread.
    void store(QString key, QString secret);
    void remove(QString key);

    [[nodiscard]] bool isRestoreInFlight() const { return restoreInFlight_; }
    void discardPendingRestore();

    [[nodiscard]] static Qt::ConnectionType completionConnectionType() {
        return kCompletionConnectionType;
    }

private:
    void enqueue(Request request);

    QObject* guiReceiver_;
    Backend backend_;
    std::unique_ptr<QThread> workerThread_;
    QObject* worker_ = nullptr;
    /// Set by the destructor before the join. A shared_ptr so the flag itself
    /// survives a failed join: an outliving queued lambda reads its own copy and
    /// bails instead of dereferencing a destroyed CredentialStoreWorker (T0032).
    std::shared_ptr<std::atomic<bool>> shuttingDown_ =
        std::make_shared<std::atomic<bool>>(false);
    bool restoreInFlight_ = false;
    bool restoreDiscarded_ = false;
    quint64 restoreGeneration_ = 0;
    std::vector<Completion> restoreCompletions_;

    static constexpr Qt::ConnectionType kCompletionConnectionType = Qt::QueuedConnection;
};

class SunoClient : public QObject {
    Q_OBJECT

public:
    using ReplyFactory = std::function<QNetworkReply*(const QNetworkRequest&, const std::string&,
                                                      const QByteArray&)>;

    explicit SunoClient(QString deviceId = {}, QObject* parent = nullptr,
                        CredentialStoreWorker::Backend credentialStoreBackend = {},
                        ReplyFactory replyFactory = {});
    ~SunoClient() override;

    // ── Credentials ─────────────────────────────────────────────────────
    /// Set/replace the captured Cookie header. Persists to CredentialStore
    /// ("suno/default") and kicks a bearer fetch when it changed.
    void setCookie(const std::string& cookie);
    /// Set a raw bearer JWT directly (e.g. pasted into settings).
    void setToken(const std::string& token);

    /// Force a fresh bearer exchange even when setCookie() saw no change.
    /// setCookie() no-ops on an identical header, so without this a re-import
    /// after a failed verification kicks no request and leaves the card on
    /// "verifying" forever. Returns early if an exchange is already in flight.
    void reverifyStoredCredential();
    std::string getCookie() const { return credentials_.cookieHeader.toStdString(); }
    QString configuredCredential() const { return configuredCredential_; }
    QString token() const { return bearer_.jwt; }
    bool isAuthenticated() const;

    /// Re-read secrets from CredentialStore (the settings panel may have
    /// replaced them) and apply. No-op when nothing changed.
    void reloadStoredCredentials();

    /// Local-only sign-out: clear both persisted credential records and stop
    /// refresh work. This never claims or performs a remote Suno logout.
    void clearLocalCredentials();

    // ── API Methods ─────────────────────────────────────────────────────
    /// POST /api/feed/v3 [T1]: cursor-based library page. nullopt cursor = first
    /// page; exhaustion lands in nextCursor()/hasMorePages() after the parse.
    /// `searchText` is server-side library search (§4.5, [T1] 2026-11-08), sent as
    /// `filters.searchText`; empty omits the key, preserving the pre-search wire
    /// shape exactly.
    void fetchLibraryPage(std::optional<QString> cursor, int limit = 20,
                          const QString& searchText = {});
    /// Cursor state from the most recent feed reply.
    const QString& nextCursor() const { return nextCursor_; }
    bool hasMorePages() const { return hasMore_; }
    void fetchAlignedLyrics(const std::string& clipId);
    /// POST /api/mango/rights: the content key for an encrypted media body.
    /// The reply is a key wrapped under SHA-256 of the requesting token, so the
    /// unwrap happens here where the bearer is known; the caller gets plain key
    /// material or a reason.
    void requestContentKey(const std::string& clipId,
                            std::function<void(std::expected<ContentKey, QString>)> callback);
    void initiateWavConversion(const std::string& clipId);
    void pollWavFile(const std::string& clipId, int maxAttempts = 60);

    void generate(const std::string& prompt, const std::string& tags, bool makeInstrumental = false,
                  const std::string& model = "chirp-v3.5");

    /// Run an authenticated request through the rate-limiting queue. Waits for a
    /// bearer when only a cookie is available. 401/403 refreshes the bearer and
    /// retries once; 429/430/5xx backs off per clamped `Retry-After` and retries
    /// once. Both are gated on `retryOnUnauthorized` — the one place a caller says
    /// whether this request may be re-sent at all. The callback owns the reply.
    void enqueueAuthenticatedRequest(const QString& endpoint, const std::string& method,
                                     const QByteArray& data,
                                     std::function<void(QNetworkReply*)> callback,
                                     bool retryOnUnauthorized = true);

    /// The ONE way to read the body of a reply this client issued.
    ///
    /// Tracked replies are armed with an `http::BodyReader` pumped from
    /// `readyRead`, so bytes leave Qt's buffer as they arrive and an over-cap body
    /// aborts mid-stream. This accessor drains any remainder and returns what the
    /// reader holds.
    ///
    /// It is the only accessor because the two are mutually exclusive on a pumped
    /// reply and the failure is silent: `readAll()` on a pumped reply returns an
    /// empty QByteArray, indistinguishable from a server that sent nothing, so a
    /// half-converted call site reports "invalid JSON" instead of an error. One
    /// accessor makes that path unreachable by construction.
    ///
    /// The error names the limit because a breached cap aborts the reply, leaving
    /// `errorString()` as a useless "Operation canceled". Repeatable while the
    /// reply is tracked; after untracking, a breached reply reports its diagnosis
    /// exactly once and then as unknown.
    [[nodiscard]] std::expected<QByteArray, QString> readTrackedBody(QNetworkReply* reply);

    /// Replies holding a pumped body buffer. Each may retain up to
    /// `http::maxResponseBytes`, so this says whether a client is accumulating
    /// readers.
    [[nodiscard]] std::size_t trackedReaderCount() const { return bodyReaders_.size(); }

    /// Breaches carried past teardown, waiting to be reported by
    /// `readTrackedBody`. A `PolicyFailure`, not a body; dead keys are pruned on
    /// every untrack, so it cannot grow unbounded.
    [[nodiscard]] std::size_t carriedFailureCount() const { return bodyFailures_.size(); }

    QNetworkAccessManager* networkManager() { return manager_; }

    // ── Auth state (see auth::AuthState) ────────────────────────────────
    auth::AuthState authState() const { return authState_; }
    /// Last Clerk/storage failure classification, published on this QObject's
    /// thread; the atomic keeps diagnostic reads safe without exposing enum
    /// internals to QML.
    [[nodiscard]] auth::AuthFailureKind authFailureKind() const noexcept {
        return authFailureKind_.load(std::memory_order_acquire);
    }
    const QString& deviceId() const { return deviceId_; }

    // Custom signals for non-QObject consumers (managers use these).
    Signal<const std::vector<SunoClip>&> libraryFetched;
    Signal<const std::vector<SunoClip>&> generationStarted;
    Signal<std::string, std::string> alignedLyricsFetched;
    /// (clipId, reason) — the failure twin of alignedLyricsFetched. Every issued
    /// lyrics request lands in exactly one of the two, so the lyrics manager sizes
    /// its concurrency from them rather than from the global errorOccurred, which
    /// also fires for unrelated failures.
    Signal<std::string, std::string> lyricsFetchFailed;
    Signal<std::string, std::string> wavConversionReady;
    // `tokenChanged` (removed, T0031) carried the live bearer and had no
    // subscribers: an invitation to log a token, which AGENTS.md forbids. Auth
    // state is observable through authStateChanged/needsReauth already.
    Signal<std::string> errorOccurred;
    /// One feed page could not be parsed — a malformed envelope, not a transport
    /// failure (T0167). Distinct from errorOccurred, which also fires for explore,
    /// notifications and uploads: clearing a sync gate on that aborted a library
    /// sync over an unrelated lyrics failure (the T0017 coupling). Library-page
    /// faults only.
    Signal<std::string> libraryPageFailed;

signals:
    /// Touch/retry chain exhausted; user must supply fresh credentials.
    void needsReauth();
    void authStateChanged();
    /// The last auth failure changed or cleared. Not an enum argument;
    /// consumers map it to a stable string.
    void authFailureKindChanged();
    void credentialChanged();
    void credentialInvalidated();
    void credentialRestoreCompleted();

private:
    struct PendingRequest {
        QNetworkRequest request;
        std::string method;
        QByteArray data;
        std::function<void(QNetworkReply*)> callback;
        bool retriedAuth = false; ///< Already given its single 401/403 retry.
        bool retryOnUnauthorized = true;
        quint64 epoch = 0;
        bool retriedTransient = false; ///< Already given its single 429/430/5xx backoff.
    };

    struct AuthWaiter {
        quint64 epoch = 0;
        std::function<void()> proceed;
    };

    // Startup
    enum class RestoreMode {
        Startup,
        Reload,
    };
    void restoreSession(RestoreMode mode);
    void applyRestoreResult(RestoreMode mode, CredentialStoreWorker::Outcome result);

    // Auth orchestration
    void setState(auth::AuthState state);
    void setAuthFailureKind(auth::AuthFailureKind kind);
    void applyBearer(const auth::BearerToken& token);
    void scheduleProactiveRefresh();
    void ensureFreshBearer(bool force = false);
    void flushAuthWaiters();
    void invalidateRequestEpoch(const QString& reason = {});
    void resetClerkClient();
    void dropPendingAuthWork(const QString& reason);
    void onBearerReadyInternal(const auth::BearerToken& token);
    void onClerkAuthFailedInternal(const QString& reason, auth::AuthFailureKind kind);
    bool hasCredentials() const;
    bool isTrackedReply(const QNetworkReply* reply) const;
    void trackReply(QNetworkReply* reply);
    void removeTrackedReply(QNetworkReply* reply);
    void abortTrackedReplies();

    // Bounded response bodies: the reader is armed from readyRead so the cap stops
    // bytes arriving; the failure is carried out at untrack so the diagnostic
    // survives the teardown that destroys it.
    void armBodyReader(QNetworkReply* reply);
    void pumpTrackedBody(QNetworkReply* reply);
    void pruneCarriedFailures();

    // Request plumbing
    std::optional<QUrl> resolveStudioApiUrl(const QString& endpoint) const;
    std::optional<QNetworkRequest>
    createAuthenticatedRequest(const QUrl& url, const std::string& method, const QByteArray& data);
    void rejectAuthenticatedRequest(const QString& reason);
    void enqueueRequest(QNetworkRequest req, const std::string& method, QByteArray data,
                        std::function<void(QNetworkReply*)> callback, bool retriedAuth = false,
                        quint64 epoch = 0, bool retryOnUnauthorized = true);
    void processQueue();
    void handleReplyFinished(QNetworkReply* reply, PendingRequest&& pending);
    void scheduleTransientRetry(PendingRequest pending, std::int64_t delayMs);
    void withValidToken(std::function<void()> proceed);
    void handleJsonReply(QNetworkReply* reply, std::function<void(const QJsonDocument&)> handler);
    void handleNetworkError(QNetworkReply* reply);

    // Reply handlers (existing API surface)
    void onLibraryReply(QNetworkReply* reply);
    void onGenerateReply(QNetworkReply* reply);
    void onWavConversionInitiated(const std::string& clipId, QNetworkReply* reply);

    QNetworkAccessManager* manager_;
    ReplyFactory replyFactory_;
    std::deque<PendingRequest> requestQueue_;
    QTimer* queueTimer_;
    /// One-shot backoff for a 429/430/5xx re-send. Separate from queueTimer_,
    /// which is the 1 req/s pacing clock, not a deadline.
    QTimer* transientRetryTimer_;
    std::deque<PendingRequest> transientQueue_;
    quint64 requestEpoch_ = 1;
    std::vector<QPointer<QNetworkReply>> activeReplies_;

    // One reader per tracked reply. Keyed by raw pointer and strictly shorter
    // lived than the reply: armed in trackReply(), released in
    // removeTrackedReply(), cleared wholesale in abortTrackedReplies().
    QHash<QNetworkReply*, http::BodyReader> bodyReaders_;

    /// A breach carried past the teardown of the reader that detected it.
    struct CarriedBodyFailure {
        http::PolicyFailure failure;
        /// Set the moment `readTrackedBody` hands this diagnosis to a caller.
        ///
        /// One observed ordering, all inside a single `feed()` call, because
        /// `PumpingReply::abort()` emits `finished()` synchronously: abort ->
        /// `handleReplyFinished` arms its untrack guard -> callback calls
        /// `readTrackedBody`, which still finds the reader and serves the sticky
        /// failure (diagnosis #1) -> the guard fires and `removeTrackedReply`
        /// re-inserts the same failure -> the next ask reports it again. This flag
        /// is set by the first read and honoured by the re-insert, so the sentence
        /// is delivered once. It lives beside the failure it describes so the two
        /// cannot drift apart.
        bool delivered{false};
    };

    /// Reply -> the breach to report for it, and whether it was reported.
    ///
    /// The copy exists because the reader holding the sticky `PolicyFailure` is
    /// destroyed on untrack, and that failure is the only thing naming the limit:
    /// without it a deliberately aborted reply reports only "Operation canceled".
    /// Consumed by the first read for its own reply and pruned when the key dies.
    QHash<QNetworkReply*, CarriedBodyFailure> bodyFailures_;

    // Auth subsystem
    auth::ClerkAuthClient* clerk_;
    std::unique_ptr<CredentialStoreWorker> credentialStoreWorker_;
    auth::Credentials credentials_;
    QString configuredCredential_;
    auth::BearerToken bearer_;
    auth::AuthState authState_ = auth::AuthState::Disconnected;
    std::atomic<auth::AuthFailureKind> authFailureKind_{auth::AuthFailureKind::None};
    QString lastActiveSessionId_;
    QString deviceId_;
    QTimer* refreshTimer_;       ///< Proactive bearer refresh at expiry-minus-margin.
    bool clerkExchangeInFlight_ = false; ///< One Clerk exchange at a time.
    /// The outstanding exchange is a tokens request, the only case where a
    /// protocol/shape failure may fall back to touch (see
    /// onClerkAuthFailedInternal): a rejected credential must fail at once, since
    /// touch would be rejected with the same cookies.
    bool tokensExchangeInFlight_ = false;
    /// Touch was already tried for the current logical exchange, so a second
    /// failure is terminal rather than a loop.
    bool touchFallbackAttempted_ = false;
    bool refreshAfterRestore_ = false;
    quint64 authExchangeEpoch_ = 0;

    // Uniform 401 handling
    std::deque<PendingRequest> retryQueue_;
    std::vector<AuthWaiter> authWaiters_;

    // Feed pagination truth (from the last /feed/v3 envelope)
    QString nextCursor_;
    bool hasMore_ = false;

    const QString API_BASE = qstr(vc::suno::endpoints::API_BASE);
};

} // namespace vc::suno
