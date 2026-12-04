#pragma once

#include "AuthTypes.hpp"
#include "suno/HttpPolicy.hpp"

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>

#include <optional>

class QNetworkReply;
class QNetworkRequest;
class QUrl;

namespace vc::suno::auth {

/// Secret-free classification of the most recently completed auth request.
enum class AuthFailureKind {
    None,
    NoActiveSession,
    RejectedCredential,
    ProtocolMismatch,
    MalformedResponse,
};

/// Stable, QML-facing identifier for an AuthFailureKind. This lives beside the
/// enum so a new kind fails to build here rather than silently defaulting in
/// the bridge (T0064).
[[nodiscard]] const char* authFailureKindId(AuthFailureKind kind) noexcept;

/// User-facing sentence for an AuthFailureKind, or the empty string for
/// AuthFailureKind::None. Same ownership rule as authFailureKindId.
[[nodiscard]] const char* authFailureMessage(AuthFailureKind kind) noexcept;

/// Type of value found in the single persisted `suno/default` slot. This is
/// an internal auth-module classification and is never exposed to QML.
enum class StoredCredentialShape {
    Empty,
    BearerToken,
    ClerkCookieHeader,
    Unsupported,
};

struct StoredCredentialClassification {
    StoredCredentialShape shape = StoredCredentialShape::Empty;
    AuthFailureKind failureKind = AuthFailureKind::None;
    /// Secret-free diagnostic suitable for logs and the local auth UI.
    QString safeDiagnostic;
};

/// Classifies a credential by shape only: JWTs by the module's decoder, cookie
/// headers by name=value pairs plus at least one capture-proven Clerk cookie.
/// Matching is by name PREFIX, since Clerk instance-suffixes cookies and a jar
/// may carry only suffixed forms (`__client`, `__client_uat`, `__session`).
/// Shape, not sufficiency: a Clerk header can still be rejected by the server.
[[nodiscard]] StoredCredentialClassification classifyStoredCredential(
        const QString& value);

/// Lifetimes the captured Clerk envelope reports (epoch-ms in JSON; see
/// `LOGIN-CAPTURE-FINALIZATION.md` and `TOUCH-TOKENS-SHAPES.md`):
/// `cookie_expires_at`, plus `abandon_at`/`expire_at` on the selected session.
/// A field is `nullopt` when its value was missing, non-numeric or out of range —
/// never a fabricated date, and never a reason to reject a credential. UTC.
struct CredentialExpiry {
    std::optional<QDateTime> cookieExpiresAt;
    std::optional<QDateTime> sessionAbandonAt;
    std::optional<QDateTime> sessionExpiresAt;
};

/// Advisory sentence naming the earliest known credential death, or `nullopt`
/// when no date is known or it is far away. Must never gate a request, block
/// sign-in, or clear credentials.
///
/// Warns inside 30 days of `now` (including past): long enough to re-import from
/// another browser, short enough that a multi-year Clerk expiry stays silent for
/// most of its life. An invalid `now` becomes the current UTC time so a
/// default-constructed QDateTime cannot silence the advisory.
[[nodiscard]] std::optional<QString> reimportAdvisory(const CredentialExpiry& expiry,
                                                      QDateTime now);

class ClerkAuthClient : public QObject {
    Q_OBJECT

public:
    static constexpr const char* AUTH_BASE = "https://auth.suno.com/v1";

    explicit ClerkAuthClient(QObject* parent = nullptr);
    ~ClerkAuthClient() override;
    ClerkAuthClient(const ClerkAuthClient&) = delete;
    ClerkAuthClient& operator=(const ClerkAuthClient&) = delete;

    /// GET the Clerk client envelope and emit bearerReady() with the token of
    /// the last-active session (decoded expiry included), or authFailed().
    void fetchBearer(const Credentials& creds);

    /// POST a touch for `sessionId` to mint a fresh bearer token.
    void touch(const Credentials& creds, const QString& sessionId);

    /// POST `sessions/{sessionId}/tokens` -> bearerReady() or authFailed().
    ///
    /// The tokens-first route (T0141, `TOUCH-TOKENS-SHAPES.md`): the 2026-09-24
    /// capture shows an empty form body and a 200 of exactly `{"jwt": "<bearer>"}`.
    /// SunoClient falls back to touch() on a protocol/shape error, since neither
    /// route is proven sufficient alone. The body names no session, so the minted
    /// token's `sid` claim is checked against `sessionId` (T0340): a mismatch is
    /// ProtocolMismatch, an absent claim is tolerated (the URL named it).
    void mintBearerViaTokens(const Credentials& creds, const QString& sessionId);

    /// Classification of the most recently completed request. Reset to None
    /// when a request starts and after a successful bearer exchange.
    [[nodiscard]] AuthFailureKind failureKind() const noexcept { return failureKind_; }

    /// Lifetimes from the last parsed client envelope. Empty until a
    /// `GET /v1/client` or `touch` succeeds — tokens returns only `{jwt}`.
    /// Advisory: reading it never affects a request.
    [[nodiscard]] const CredentialExpiry& lastCredentialExpiry() const noexcept {
        return lastCredentialExpiry_;
    }

signals:
    void bearerReady(const vc::suno::auth::BearerToken& token);
    void authFailed(const QString& reason);

private:
    friend class ClerkAuthClientTestAccess;

    /// Everything a reply handler needs for one logical request.
    struct CallContext {
        /// Which route this reply belongs to: the body parser is chosen by
        /// it (the tokens `{jwt}` shape is not an envelope).
        enum class Kind { FetchBearer, Touch, Tokens };
        Credentials creds;
        QString sessionId; ///< Empty for fetchBearer.
        Kind kind = Kind::FetchBearer;
    };

    void startClientFetch(CallContext ctx);
    void startTouch(CallContext ctx);
    void startTokens(CallContext ctx);

    /// Arm the response cap, issue the request, wire the pump. Returns nullptr
    /// (after a named failure) when no cap could be established: an unbounded body
    /// must not be requested. `ctx` is kept until the reply finishes so handleReply
    /// can dispatch on its route.
    QNetworkReply* startBounded(const QNetworkRequest& request,
                                const std::optional<QByteArray>& postBody,
                                CallContext ctx);

    /// One incremental, bounded read of whatever the reply currently holds.
    void pumpBody(QNetworkReply* reply);

    void handleReply(QNetworkReply* reply);
    void handleEnvelopeBody(const QByteArray& body, const CallContext& ctx);
    void handleTokensBody(const QByteArray& body, const CallContext& ctx);

    [[nodiscard]] static AuthFailureKind classifyHttpFailure(int status) noexcept;
    [[nodiscard]] static QString httpFailureReason(int status);

    /// Sentence for a non-2xx Clerk reply (T0341): 429/430 uses its `Retry-After`,
    /// else a bounded `errors[0].code` map, else httpFailureReason(status). The
    /// body is never echoed.
    [[nodiscard]] static QString failureReason(int status, const QByteArray& body,
                                               const QByteArray& retryAfterHeader);
    void emitFailure(AuthFailureKind kind, const QString& reason);

    /// Abort every in-flight reply; called from the destructor so QNAM never
    /// touches a dead owner.
    void abortInflight();

    static QNetworkRequest makeRequest(const QUrl& url, const Credentials& creds, bool isPost);

    QNetworkAccessManager* nam_ = nullptr;

    /// In-flight replies (aborted on destruction). QPointer guards against a
    /// reply that already self-destructed via deleteLater().
    QList<QPointer<QNetworkReply>> inflight_;

    /// One bounded reader per in-flight reply, drained from `readyRead` rather than
    /// slurped in `finished()`. Erased in handleReply, cleared in abortInflight().
    QHash<QNetworkReply*, vc::suno::http::BodyReader> readers_;

    /// One context per in-flight reply, same lifecycle as readers_: retained
    /// in startBounded so handleReply knows which route a body came from.
    QHash<QNetworkReply*, CallContext> contexts_;

    QString lastObservedSessionId_;

    CredentialExpiry lastCredentialExpiry_;

    AuthFailureKind failureKind_ = AuthFailureKind::None;
};

} // namespace vc::suno::auth
