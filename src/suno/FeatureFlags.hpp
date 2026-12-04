#pragma once
// FeatureFlags.hpp - the ONE owner of "which Suno surfaces may this client use, and why".
//
// `GET /api/session/` carries a `flags` map that nobody in the tree read, which is
// why `SunoBridge::generationAvailable()` is a hardcoded false behind a real model
// dropdown. This file decides; it never fetches - `parseSessionCapabilities` takes
// a QJsonObject the caller already has, and there is no network code here.
//
// Two axes, deliberately apart:
//   * The flag map is DATA, server-owned and drifting: anonymous prod 47 flags,
//     anonymous staging 58, authenticated prod 57. The anonymous map is a strict
//     subset (10 account-gated flags are missing), so no constexpr list of flag
//     names is correct - this file knows the name of no flag at all.
//   * The feature catalog is CODE: which surfaces we might offer, which server
//     flags each keys on, and the evidence floor it demands. A flag name appears
//     as one input to one gate, never as an assertion that the flag exists.
//
// Tolerant on the wire (a wrong-typed field is skipped, never fatal), strict on
// evidence: GateResolver refuses any surface below hosts::Evidence::Captured, and
// no flag, config, tier or capability can override that. A server flag is the
// server saying it has a feature, not showing us its contract.
//
// Resolution order in GateResolver::evaluate, first decision wins:
//   1. Excluded          - deliberate product/legal decision, with the reason
//   2. EvidenceBlocked   - below Captured, unconditional
//   3. ServerGated       - surface exists only on a higher tier
//   4. ServerGated       - required flags absent or explicitly false
//   5. LocallyDisabled   - flag present, client switch off (every switch starts off)
//   6. Available
// Personas, RealtimePush, AccountDeletion and ExperimentalOrchestrator resolve
// EvidenceBlocked today; that is the point, not an oversight.
//
// Nothing here returns std::expected: the parse cannot fail by design and
// `setLocallyEnabled`'s bool is the outcome a caller needs. Do not wrap a total
// function in ceremony.

#include "suno/CapturedHosts.hpp"

#include <QJsonObject>
#include <QString>

#include <array>
#include <cstddef>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc::suno {

/// How the `flags` key arrived, so diagnostics can say "never mentioned" rather
/// than "not an object" - the difference between a dark UI and a mis-parse.
enum class FlagMapShape {
    /// No `flags` key at any tolerated depth.
    Absent,
    /// Present but not an object; recorded and skipped, the envelope still parses.
    NotAnObject,
    /// Parsed as an object. An empty object is still Present.
    Present,
};

/// Flag names, ordered by a transparent comparator.
///
/// `std::unordered_set` with heterogeneous lookup does not build here: on the
/// macOS CommandLineTools libc++, `contains(std::string_view)` has no matching
/// overload. `std::set` with `std::less<>` has had it since C++14 and works on
/// both toolchains with no allocation per probe; at 47-57 short entries the
/// O(log n) comparisons beat a hash that would allocate a std::string per lookup.
using FlagNameSet = std::set<std::string, std::less<>>;

/// The gating plane of one `GET /api/session/` envelope.
///
/// Presence and truth are separate fields on purpose: reading a `false` entry as
/// "present" would unlock a surface the server just switched off, and splitting
/// the sets makes that fail-open bug impossible.
struct SessionCapabilities {
    /// Names not sent as `false` (enabled, or at least not disabled).
    FlagNameSet flags;

    /// Names sent as explicit JSON `false`, so a diagnostic can say "exists and
    /// was turned off" instead of "no such feature".
    FlagNameSet flagsFalse;

    /// Names whose value was neither true nor false. Treated as NOT false, hence
    /// enabled: the server enforces its own entitlements, so the worst case is a
    /// visible control the server refuses.
    FlagNameSet flagsNonBool;

    /// The `flags` map as received, without re-walking the nesting.
    QJsonObject flagsRaw;

    /// Where `flags` was found.
    FlagMapShape flagMapShape{FlagMapShape::Absent};

    /// `roles`, verbatim. Empty anonymously.
    QJsonObject roles;

    /// `statsig_custom_properties`, verbatim: the only observed carrier of plan
    /// and US state for a signed-in account. Preserved, never interpreted.
    QJsonObject statsigCustom;

    /// `configs["gen-endpoint"]`, the server-selected generate route. Null on
    /// every anonymous read, which is what makes it a signal rather than a constant.
    std::optional<std::string> genEndpoint;

    /// `experiments`, verbatim. Null anonymously.
    QJsonObject experiments;

    /// `data_sharing_consent`, verbatim and uncharacterised by any capture.
    /// Reading a consent record is not writing one.
    QJsonObject dataSharingConsent;

    /// The whole envelope, nesting included.
    QJsonObject raw;

    /// True when the server enabled `name`. The query GateResolver uses.
    [[nodiscard]] bool hasFlag(std::string_view name) const { return flags.contains(name); }

    /// True when the server mentioned `name` at all: separates "not for this
    /// account" from "not a feature we know about".
    [[nodiscard]] bool hasFlagEntry(std::string_view name) const {
        return flags.contains(name) || flagsFalse.contains(name);
    }

    /// Distinct flag names across the enabled and disabled sets - the presence
    /// count the corpus quotes (47 anonymous prod, 57 authenticated).
    /// `flagsNonBool` is not added: its names already appear in `flags`.
    [[nodiscard]] int flagCount() const {
        return static_cast<int>(flags.size() + flagsFalse.size());
    }
};

/// Tolerant, total parse of one `GET /api/session/` envelope: never throws, cannot
/// fail. A non-object `flags`, a null `configs`, a missing key or a non-bool value
/// is recorded and stepped over, because refusing the envelope would throw away the
/// one thing this endpoint is uniquely good for. Nothing is invented.
[[nodiscard]] SessionCapabilities parseSessionCapabilities(const QJsonObject& envelope);

/// A product surface this client might offer, in catalog order: the catalog is
/// stored in this order, a static_assert pins it, and `evaluateAll` relies on it.
///
/// The first nineteen are the original set; the last eight exist because the
/// inventory's §4 areas do not fit them honestly. `Billing` is the read-only
/// surface and must not be dragged down by the excluded mutations, and folding
/// personalization into `Personas` would bury a `[T1]` surface behind a gate that
/// is blocked.
enum class FeatureGate {
    Library,
    Explore,
    Notifications,
    Playlists,
    Projects,
    Generation,
    Upload,
    CustomModels,
    Contests,
    Personas, ///< Voices.
    Styles,
    LyricsCowrite,
    VideoGeneration,
    Stems,
    Sharing,
    RealtimePush,
    ExperimentalOrchestrator,
    Billing,
    AccountDeletion,

    // Areas with no honest home above.
    AccountProfile,       ///< session/user/profile/onboarding, personalization
    ClipRelations,        ///< parent, remixes, similar, comments
    Rights,               ///< attribution, mango rights, trust-safety appeals
    MediaDelivery,        ///< playback and download from captured media hosts
    AppChrome,            ///< modals and CMS nudges
    MusicPlayer,          ///< cross-device playbar state
    BillingMutations,     ///< EXCLUDED: money-moving subscription writes
    PrivacyConsentWrites, ///< EXCLUDED: consent records written for the user
};

/// Gate count and resolver switch-table size. A static_assert in the .cpp pins it
/// to featureCatalog().size(), so a new enumerator without a row is a build error.
inline constexpr std::size_t kFeatureGateCount =
        static_cast<std::size_t>(FeatureGate::PrivacyConsentWrites) + 1;

/// `const char*` deliberately: QCOMPARE needs exactly this return type to compare
/// an enum in a test.
[[nodiscard]] constexpr const char* toString(const FeatureGate gate) noexcept {
    switch (gate) {
        case FeatureGate::Library:
            return "library";
        case FeatureGate::Explore:
            return "explore";
        case FeatureGate::Notifications:
            return "notifications";
        case FeatureGate::Playlists:
            return "playlists";
        case FeatureGate::Projects:
            return "projects";
        case FeatureGate::Generation:
            return "generation";
        case FeatureGate::Upload:
            return "upload";
        case FeatureGate::CustomModels:
            return "custom-models";
        case FeatureGate::Contests:
            return "contests";
        case FeatureGate::Personas:
            return "personas";
        case FeatureGate::Styles:
            return "styles";
        case FeatureGate::LyricsCowrite:
            return "lyrics-cowrite";
        case FeatureGate::VideoGeneration:
            return "video-generation";
        case FeatureGate::Stems:
            return "stems";
        case FeatureGate::Sharing:
            return "sharing";
        case FeatureGate::RealtimePush:
            return "realtime-push";
        case FeatureGate::ExperimentalOrchestrator:
            return "experimental-orchestrator";
        case FeatureGate::Billing:
            return "billing";
        case FeatureGate::AccountDeletion:
            return "account-deletion";
        case FeatureGate::AccountProfile:
            return "account-profile";
        case FeatureGate::ClipRelations:
            return "clip-relations";
        case FeatureGate::Rights:
            return "rights";
        case FeatureGate::MediaDelivery:
            return "media-delivery";
        case FeatureGate::AppChrome:
            return "app-chrome";
        case FeatureGate::MusicPlayer:
            return "music-player";
        case FeatureGate::BillingMutations:
            return "billing-mutations";
        case FeatureGate::PrivacyConsentWrites:
            return "privacy-consent-writes";
    }
    return "unknown";
}

/// Why a surface is off. "Disabled" alone is not actionable.
enum class GateStatus {
    /// Evidence, flags, tier and client switch all permit it.
    Available,
    /// Evidence permits it, but the account lacks the flag or the surface is not
    /// on the active tier.
    ServerGated,
    /// Evidence and flag permit it; the client switch is off.
    LocallyDisabled,
    /// Evidence floor below `Captured`. Never available (step 2).
    EvidenceBlocked,
    /// Deliberate product or legal decision; carries an `ExclusionReason`.
    Excluded,
};

[[nodiscard]] constexpr const char* toString(const GateStatus status) noexcept {
    switch (status) {
        case GateStatus::Available:
            return "available";
        case GateStatus::ServerGated:
            return "server-gated";
        case GateStatus::LocallyDisabled:
            return "locally-disabled";
        case GateStatus::EvidenceBlocked:
            return "evidence-blocked";
        case GateStatus::Excluded:
            return "excluded";
    }
    return "unknown";
}

/// Why a gate is `Excluded`. `None` means "not excluded", so no parallel bool can
/// disagree with it.
enum class ExclusionReason {
    None,
    /// Subscription cancel/pause/change-plan, coupons, checkout and auto-reload:
    /// a support and terms-of-service surface. A capture does not change that.
    MoneyMoving,
    /// Consent records (`data-sharing-consent`, `vip_program_acceptance`) written
    /// on the user's behalf. A legal-terms problem, not a missing feature.
    LegalConsentWrite,
};

[[nodiscard]] constexpr const char* toString(const ExclusionReason reason) noexcept {
    switch (reason) {
        case ExclusionReason::None:
            return "none";
        case ExclusionReason::MoneyMoving:
            return "money-moving";
        case ExclusionReason::LegalConsentWrite:
            return "legal-consent-write";
    }
    return "unknown";
}

/// One catalog row: a compile artifact, so it cannot drift from the shipped binary.
struct FeatureDefinition {
    FeatureGate gate;
    /// Short human name for a UI row; also printed by diagnostics, so no emoji.
    std::string_view title;
    /// Owning area, matching the inventory's route sections.
    std::string_view area;
    /// Evidence floor: the strongest of the routes behind the gate. A surface is
    /// only as evidenced as its least-evidenced half.
    hosts::Evidence evidence;
    /// Comma-separated flags, ALL of which must be present and not false (AND, not
    /// OR). Empty means not flag-gated, which is a real and common answer.
    std::string_view serverFlags;
    /// Lowest tier on which the surface exists; Staging-only surfaces are
    /// ServerGated on Production.
    hosts::Tier minTier{hosts::Tier::Production};
    /// `None` for everything except the two excluded surfaces.
    ExclusionReason exclusion{ExclusionReason::None};
    /// Why this grade, and what would change it. Every row has one.
    std::string_view note;
};

/// The catalog in `FeatureGate` order; every gate exactly once. Static_asserts in
/// the .cpp pin order and coverage, so a new enumerator without a row fails the
/// build instead of resolving to nothing.
[[nodiscard]] std::span<const FeatureDefinition> featureCatalog() noexcept;

/// The row for `gate`, or `nullptr` (impossible today) so a future enumerator
/// cannot turn a diagnostic into a crash.
[[nodiscard]] const FeatureDefinition* findFeature(FeatureGate gate) noexcept;

struct GateVerdict {
    GateStatus status{GateStatus::EvidenceBlocked};
    FeatureGate gate{FeatureGate::Library};
    /// The user-facing sentence: names the missing flag, evidence grade, tier or
    /// switch - never a bare "disabled".
    QString reason;
};

/// Decides availability from three inputs: what the server sent, the active tier,
/// and what this client switched on.
///
/// Default-constructed it resolves every gate to something other than Available:
/// switches start off, and the evidence floor plus both exclusions hold regardless.
/// That is the fail-closed default stated once, replacing a hardcoded false per
/// caller.
class GateResolver {
public:
    GateResolver() = default;

    /// Replace the capability set. A signed-out resolver holds an empty one and
    /// every flag-gated surface reads ServerGated - correct, because an account
    /// with no map does not have every feature.
    void setCapabilities(SessionCapabilities caps);

    /// Adopt the host tier policy. Until called, the default-constructed
    /// `TierPolicy` (the captured production allowlist) applies.
    void setTierPolicy(const hosts::TierPolicy& tier);

    /// The client-side master switch for one gate. Off by default.
    ///
    /// Returns false and changes nothing when the gate's evidence is below
    /// Captured or it carries an exclusion: storing the flag anyway would leave
    /// the switch true while the verdict said EvidenceBlocked. `[[nodiscard]]`
    /// because a refused enable that nobody noticed looks like an accepted one.
    [[nodiscard]] bool setLocallyEnabled(FeatureGate gate, bool enabled);

    [[nodiscard]] GateVerdict evaluate(FeatureGate gate) const;

    [[nodiscard]] bool isAvailable(FeatureGate gate) const {
        return evaluate(gate).status == GateStatus::Available;
    }

    /// Everything, in catalog order, for a diagnostics panel.
    [[nodiscard]] std::vector<GateVerdict> evaluateAll() const;

    /// The parsed capabilities, read-only; the resolver never mutates them.
    [[nodiscard]] const SessionCapabilities& capabilities() const { return caps_; }

private:
    /// False when the gate is below the evidence floor or excluded - the two
    /// conditions under which `setLocallyEnabled` must refuse.
    [[nodiscard]] bool switchMayHold(FeatureGate gate) const;

    SessionCapabilities caps_{};
    hosts::TierPolicy tier_{};
    std::array<bool, kFeatureGateCount> locallyEnabled_{};
};

} // namespace vc::suno
