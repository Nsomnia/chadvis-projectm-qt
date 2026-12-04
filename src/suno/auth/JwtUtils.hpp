#pragma once
// JwtUtils.hpp - decode-only JWT helpers.
//
// We are a client: Clerk signs and verifies tokens on its side, so there is
// deliberately NO signature verification here. These helpers only unpack the
// payload so expiry and claim data can drive refresh scheduling.

#include "AuthTypes.hpp"

#include <QJsonObject>
#include <QString>
#include <expected>
#include <string_view>

namespace vc::suno::auth {

class JwtUtils {
public:
    /// Grace window isExpired() has always applied: a token inside it is not
    /// dead, it is stale, and the caller should prefer a fresh one.
    static constexpr qint64 kDefaultExpiryGraceSecs = 300;

    /// Why the "exp" claim cannot be used to schedule against a token: "absent"
    /// and "expired" are different failures and must not share one
    /// representation. expiryEpochSecs() reports 0 for both, and the old
    /// isExpired() read that as "never expires" — a fail-open that installed an
    /// exp-less token with no refresh timer armed.
    enum class ExpiryDefect {
        None,        ///< Present, integral, positive, and still in the future.
        Missing,     ///< No "exp" claim at all.
        /// Present but not a whole number of seconds inside `qint64`: not a number
        /// (string, bool, null), fractional, or too large/non-finite to narrow
        /// (NaN, ±inf, 1e300). One bucket because they share a fix (refuse) and a
        /// remedy (new token). The cast is bounded before it happens, so
        /// out-of-range is a refusal rather than undefined behaviour.
        NotIntegral,
        NotPositive, ///< Integral, but <= 0, so not an epoch-seconds instant.
        Elapsed,     ///< Integral and positive, but already reached.
    };

    /// Split "header.payload.signature", base64url-decode the payload segment
    /// (missing padding and the '-'/'_' alphabet both handled) and parse it as
    /// a JSON object. Returns a descriptive error for any malformed input
    /// instead of crashing.
    [[nodiscard]] static std::expected<QJsonObject, QString> claims(const QString& jwt);

    /// "exp" in epoch seconds; 0 when absent/unparseable. Lossy on purpose and
    /// only safe where a usable instant is wanted (fromJwt()). Because 0 also
    /// means "no such claim", never use it to decide acceptance — use
    /// hasUsableLifetime() or expiryDefect().
    [[nodiscard]] static qint64 expiryEpochSecs(const QJsonObject& claims);

    /// Classify the "exp" claim. `graceSecs` moves the Elapsed boundary forward
    /// exactly as isExpired() always has (0 = already reached, the default 300 =
    /// stale), so switching isExpired() onto this changes no behaviour.
    [[nodiscard]] static ExpiryDefect expiryDefect(const QJsonObject& claims,
                                                   qint64 graceSecs = kDefaultExpiryGraceSecs);

    /// The accept/reject gate: "exp" present, integral, positive and in the
    /// future. No grace window on purpose — a token one second from expiry is
    /// usable now. Callers wanting the "prefer a fresher one" window use
    /// expiryDefect() instead. A token failing this cannot be refreshed, so
    /// accepting it means "use it until the server 401s".
    [[nodiscard]] static bool hasUsableLifetime(const QJsonObject& claims);

    /// True when "exp" exists and now + graceSecs reached it. A token without a
    /// usable "exp" is unusable, not "not yet expired" — hasUsableLifetime()
    /// reports that. Stays a pure elapsed-time question so it is never mistaken
    /// for acceptance.
    [[nodiscard]] static bool isExpired(const QJsonObject& claims,
                                        qint64 graceSecs = kDefaultExpiryGraceSecs);

    /// Tolerant string lookup. Claim keys frequently carry vendor prefixes
    /// such as "suno.com/claims/user_id": an exact key match wins first, then
    /// any key whose path ends with "/name". Empty string when not found.
    [[nodiscard]] static QString claimString(const QJsonObject& claims, std::string_view name);

    /// Decode a JWT into a BearerToken with the exp-derived expiry. Never fails —
    /// a token without exp gets an invalid QDateTime. Decoding is not acceptance:
    /// gate on hasUsableLifetime() before treating it as a live credential.
    [[nodiscard]] static BearerToken fromJwt(const QString& jwt);
};

} // namespace vc::suno::auth
