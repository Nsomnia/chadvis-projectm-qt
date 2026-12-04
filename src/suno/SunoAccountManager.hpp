#pragma once
// SunoAccountManager.hpp - session catalog + billing fetches.
//
// Owns GET /api/session/ and GET /api/billing/info/, routed through SunoClient's
// authenticated queue. Parses via ClipParser's tolerant accessors into captured-schema
// structs and caches the last good values for synchronous read by the QML bridge.

#include "FeatureFlags.hpp"
#include "SunoClient.hpp"
#include "SunoModels.hpp"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <optional>

class QNetworkReply;

namespace vc::suno {

/// Terms-of-service acceptance from `GET /api/user/tos_acceptance`
/// (ENDPOINT-INVENTORY §4.2, [T1]). The capture pins the two field names only, not
/// the timestamp format, so the raw value is kept and parsed tolerantly at the
/// decision site.
struct TosAcceptance {
    bool hasAcceptedTos = false;
    QString hasAcceptedTosTimestamp;
};

/// Onboarding state from `GET /api/onboarding/current` (§4.2, [T1]). The capture
/// pins no field names, so the raw object is kept rather than inventing typed
/// fields. Distinct from TosAcceptance: progress, not legal acceptance.
struct OnboardingState {
    QJsonObject raw;
};

class SunoAccountManager : public QObject {
    Q_OBJECT

public:
    explicit SunoAccountManager(SunoClient* client, QObject* parent = nullptr);
    ~SunoAccountManager() override;

    /// Fetch session catalog + billing info (after auth turns ActiveValid).
    void refreshAll();
    /// Fetch only billing (cheap post-generation refresh).
    void refreshBilling();
    /// GET-only read of terms acceptance. Acceptance is a legal act the user
    /// performs in a browser and this client never POSTs it, so no write path
    /// exists. Unknown until the first successful reply; a failed read degrades to
    /// unknown and never claims accepted.
    void refreshTosAcceptance();
    /// GET-only read of onboarding state; no onboarding write is wired. Same
    /// degrade-to-unknown rule as TOS.
    void refreshOnboardingCurrent();
    void clearSnapshots();

    /// The last successful TOS read, or nullopt when unknown (never fetched, signed
    /// out, or the last fetch failed).
    [[nodiscard]] const std::optional<TosAcceptance>& tosAcceptance() const
    {
        return tosAcceptance_;
    }
    [[nodiscard]] bool hasTosAcceptance() const { return tosAcceptance_.has_value(); }
    /// False when unknown, so a failed read cannot claim acceptance.
    [[nodiscard]] bool hasAcceptedTos() const
    {
        return tosAcceptance_.has_value() && tosAcceptance_->hasAcceptedTos;
    }
    /// Raw server timestamp, or empty when unknown.
    [[nodiscard]] QString hasAcceptedTosTimestamp() const
    {
        return tosAcceptance_.has_value() ? tosAcceptance_->hasAcceptedTosTimestamp : QString{};
    }
    /// Staleness predicate for an already-accepted account: false when not accepted
    /// (the initial prompt is a separate path), true when the timestamp precedes
    /// `2025-11-07T08:00:00Z`, and true on an unparseable timestamp (err toward
    /// asking).
    [[nodiscard]] bool needsTosReprompt() const
    {
        if (!tosAcceptance_.has_value()) {
            return false;
        }
        return needsTosReprompt(tosAcceptance_->hasAcceptedTos,
                                tosAcceptance_->hasAcceptedTosTimestamp);
    }
    /// The last successful onboarding read, or nullopt when unknown.
    [[nodiscard]] const std::optional<OnboardingState>& onboardingState() const
    {
        return onboardingState_;
    }
    [[nodiscard]] bool hasOnboardingState() const { return onboardingState_.has_value(); }
    /// Raw server object, or empty when unknown.
    [[nodiscard]] QJsonObject onboardingRaw() const
    {
        return onboardingState_.has_value() ? onboardingState_->raw : QJsonObject{};
    }
    [[nodiscard]] static bool needsTosReprompt(bool hasAcceptedTos,
                                               const QString& timestamp);
    [[nodiscard]] static std::optional<QDateTime> parseTosTimestamp(const QString& timestamp);

    // Last-known values; empty/nullopt until the first successful reply.
    [[nodiscard]] const std::optional<SunoUserSummary>& user() const { return user_; }
    [[nodiscard]] const QList<SunoModelInfo>& models() const { return models_; }

    /// The model catalogue to show a user: billing wins over session, because in
    /// every capture `/api/session/` `models` is an EMPTY array while
    /// `/api/billing/info/` carries the real catalogue with the same field shape,
    /// and the session list's web branch was measured serving a stale set. Falls
    /// back to the session list when billing yielded none, so a failed billing fetch
    /// cannot blank a working catalogue. Billing's `accessible_features` entitlement
    /// plane is not parsed yet.
    [[nodiscard]] const QList<SunoModelInfo>& preferredModels() const
    {
        return billingModels_.isEmpty() ? models_ : billingModels_;
    }
    [[nodiscard]] const std::optional<SunoBillingInfo>& billing() const { return billing_; }

    /// The gate resolver, fed from the same `/api/session/` reply this manager
    /// already fetches. That reply carries 47 flags anonymously, 57 authenticated
    /// and 58 on staging, plus `roles`, `statsig_custom_properties`, `experiments`
    /// and `configs.gen-endpoint` - all previously parsed and discarded, which is
    /// why `generationAvailable()` could only be a hardcoded false.
    ///
    /// Held here, not in SunoClient: the flags describe the account. A signed-out
    /// resolver holds an empty capability set and every flag-gated surface reads
    /// ServerGated - the correct verdict for an anonymous flag map.
    [[nodiscard]] const GateResolver& gates() const { return gates_; }
    [[nodiscard]] GateResolver& gates() { return gates_; }

signals:
    void accountInfoReady();
    void billingInfoReady();
    void accountError(const QString& message);
    /// The flag map changed, so every gate verdict may have changed. Separate from
    /// `accountInfoReady` because the UI must re-ask *why* a surface is
    /// unavailable, not merely that the account refreshed.
    void gatesChanged();
    void tosAcceptanceReady();
    void onboardingCurrentReady();

private:
    void handleSessionReply(QNetworkReply* reply);
    void handleBillingReply(QNetworkReply* reply);
    void handleTosReply(QNetworkReply* reply);
    void handleOnboardingReply(QNetworkReply* reply);

    SunoClient* client_;
    std::optional<SunoUserSummary> user_;
    QList<SunoModelInfo> models_;
    /// The authoritative catalogue from `/api/billing/info/`; see
    /// `preferredModels()`. Kept separate so a failed billing fetch cannot blank
    /// `models_`.
    QList<SunoModelInfo> billingModels_;
    std::optional<SunoBillingInfo> billing_;
    std::optional<TosAcceptance> tosAcceptance_;
    std::optional<OnboardingState> onboardingState_;
    GateResolver gates_;
};

} // namespace vc::suno
