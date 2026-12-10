#pragma once
// CapturedHosts.hpp - the ONE owner of outbound-host policy and deployment-tier gating.
//
// The host allowlist used to exist three times (AuthHeaders, SunoDownloader,
// ClipParser), each with its own literals and edge rules, none aware of tiers.
// One owner is the fix; a checklist is not.
//
// Evidence grades mirror docs/suno_api/ENDPOINT-INVENTORY.md (the API-spec master)
// so a second grading scheme cannot drift from it:
//   Captured      == [T1]: a real request AND response were observed
//   Registered    == existence proven by a 401; no contract, nothing to wire
//   ResponseValue == seen only as a URL inside another host's response, never sent to
//   Lead          == [LEAD]: a bundle string or constructed path; never wire it
// Fail closed on unverified hosts. Tier is a deployment axis, orthogonal to evidence.
// Tier matching in mayReceiveCredential is EXACT, not a floor: raising the tier
// narrows the reachable set to that tier, so "I enabled staging" can never also
// mean "and I kept talking to prod".

#include <QString>
#include <QtGlobal>

#include <optional>
#include <span>
#include <string_view>

class QUrl;

namespace vc::suno::hosts {

/// Deployment tier. Matching is exact - see the file header.
enum class Tier {
    /// Captured user-facing surfaces; the default and only tier reached unasked.
    Production,
    /// Suno's non-production API surface; needs an explicit raiseTo(Tier::Staging).
    Staging,
    /// The Orpheus/Modal surface. Named for a permanent credential refusal.
    Experimental,
};

/// `const char*`, not `std::string_view`: QCOMPARE finds `toString` by ADL and
/// needs exactly this return type to compare an enum in a test.
[[nodiscard]] constexpr const char* toString(const Tier tier) noexcept
{
    switch (tier) {
        case Tier::Production: return "production";
        case Tier::Staging: return "staging";
        case Tier::Experimental: return "experimental";
    }
    return "unknown";
}

/// Why a host is in the table: the `[T1]` / `[LEAD]` axis, readable by code.
enum class Evidence {
    /// `[T1]`. A real request and a real response were observed.
    Captured,
    /// Existence proven by a 401; no request body or response contract known.
    Registered,
    /// Seen only as a URL inside another host's response, never contacted.
    /// Distinct from `Registered` on purpose: `Registered` is established *by*
    /// sending a credential-bearing request, so grading this one `Registered`
    /// would mail a bearer to a host that never received one.
    ResponseValue,
    /// `[LEAD]`. Bundle string or constructed path. Never wire, never promote
    /// without a direct human capture.
    Lead,
};

[[nodiscard]] constexpr const char* toString(const Evidence evidence) noexcept
{
    switch (evidence) {
        case Evidence::Captured: return "captured";
        case Evidence::Registered: return "registered";
        case Evidence::ResponseValue: return "response-value";
        case Evidence::Lead: return "lead";
    }
    return "unknown";
}

/// What the host is for, named by role rather than by the subsystem using it, so
/// moving a route between services cannot silently change its allowlist.
enum class Role {
    /// The captured `/api/*` studio surface, both tiers.
    StudioApi,
    /// Clerk auth envelopes. Never hand-rolled.
    ClerkAuth,
    /// Captured media bodies: `audiopipe.suno.ai`.
    MediaOrigin,
    /// Captured artwork: the `cdn1`/`cdn2` pair.
    ArtworkOrigin,
    /// Captured progressive-media CloudFront distribution.
    CloudFront,
    /// `suno.ai` for `Origin`/`Referer` only, never a request target. `suno.com`
    /// is `StudioApi` (it is the browser's API base now) and a host gets one row.
    WebApp,
    /// Ably SSE push; known only as a response value.
    Realtime,
    /// Direct-to-storage multipart upload target, reached by SunoAudioUploadService.
    UploadOrigin,
    /// The Orpheus/Modal host: a name for a refusal, not a destination.
    ExperimentalOrchestrator,
};

[[nodiscard]] constexpr const char* toString(const Role role) noexcept
{
    switch (role) {
        case Role::StudioApi: return "studio-api";
        case Role::ClerkAuth: return "clerk-auth";
        case Role::MediaOrigin: return "media-origin";
        case Role::ArtworkOrigin: return "artwork-origin";
        case Role::CloudFront: return "cloudfront";
        case Role::WebApp: return "web-app";
        case Role::Realtime: return "realtime";
        case Role::UploadOrigin: return "upload-origin";
        case Role::ExperimentalOrchestrator: return "experimental-orchestrator";
    }
    return "unknown";
}

/// One row. `note` is load-bearing where the grade gate permits a row
/// (`Registered`): keep it short, true, and name the capture it rests on.
struct HostRule {
    /// Bare host: no scheme, no trailing slash, no trailing dot. Matched
    /// case-insensitively.
    std::string_view host;
    Tier tier;
    Evidence evidence;
    Role role;
    std::string_view note;
};

/// The table, alphabetical by host. No host without an `Evidence` grade whose
/// `note` names the capture.
[[nodiscard]] std::span<const HostRule> hostRegistry() noexcept;

/// Rows for one role, replacing per-file host literals: the downloader wants
/// `MediaOrigin`, the clip parser `ArtworkOrigin`.
[[nodiscard]] std::span<const HostRule> hostsForRole(Role role) noexcept;

/// Rows for one tier: 10 Production, 1 Staging, 1 Experimental.
/// `test_CapturedHosts.cpp` pins that census, so a divergence fails a test.
[[nodiscard]] std::span<const HostRule> hostsForTier(Tier tier) noexcept;

/// Exact, case-insensitive, allocation-free lookup. `nullptr` means unverified
/// host, which is the fail-closed answer.
[[nodiscard]] const HostRule* findRule(std::string_view host) noexcept;

/// May the evidence grade alone permit a credential?
///
/// `Lead` never, and neither does `ResponseValue`: without that exclusion the sole
/// guard against mailing the Suno bearer to a third party's realtime host was a
/// prose note in a table row. `Registered` does permit, correctly: proving a route
/// exists means having already sent it a credential and been refused.
[[nodiscard]] constexpr bool evidencePermitsCredential(Evidence evidence) noexcept
{
    return evidence == Evidence::Captured || evidence == Evidence::Registered;
}

/// Why a URL is refused. `None` is never returned by `classifyRefusal`; it exists
/// so a diagnostics panel can hold one of these.
enum class Refusal {
    /// Empty, relative or malformed: an allowlist needs an absolute URL.
    InvalidUrl,
    /// Not https: a credential would travel in the clear.
    SchemeNotHttps,
    /// Any port other than default/443.
    NonDefaultPort,
    /// userinfo present.
    UserInfoPresent,
    /// Host absent from the registry (fail closed).
    HostUnknown,
    /// A registry host whose tier the active tier does not permit.
    TierNotPermitted,
    /// A registry host at `Tier::Experimental`: permanent, at every tier.
    ExperimentalRefused,
    /// Evidence grade too weak to carry a credential.
    EvidenceTooWeak,
};

[[nodiscard]] constexpr const char* toString(const Refusal refusal) noexcept
{
    switch (refusal) {
        case Refusal::InvalidUrl: return "invalid-url";
        case Refusal::SchemeNotHttps: return "scheme-not-https";
        case Refusal::NonDefaultPort: return "non-default-port";
        case Refusal::UserInfoPresent: return "userinfo-present";
        case Refusal::HostUnknown: return "host-unknown";
        case Refusal::TierNotPermitted: return "tier-not-permitted";
        case Refusal::ExperimentalRefused: return "experimental-refused";
        case Refusal::EvidenceTooWeak: return "evidence-too-weak";
    }
    return "unknown";
}

/// The single implementation of the policy. `nullopt` means permitted; anything
/// else is the one reason it is not. `mayReceiveCredential` and
/// `TierPolicy::describeRefusal` are thin wrappers, so predicate and sentence can
/// never disagree.
[[nodiscard]] std::optional<Refusal> classifyRefusal(const QUrl& url, Tier activeTier) noexcept;

/// May this URL carry a bearer or cookie? Fails closed.
///
/// Checks in order: absolute; https; default port or 443; no userinfo; host in the
/// registry; not Experimental; tier matches exactly; evidence permits it. Registry
/// presence is not a credential grant - `cdn1.suno.ai` is listed for anonymous
/// artwork fetches.
[[nodiscard]] bool mayReceiveCredential(const QUrl& url, Tier activeTier) noexcept;

/// May this URL be fetched at all? Fails closed.
///
/// Same checks as the credential path but no evidence gate, because artwork and
/// audio carry no secret and refusing them on `EvidenceTooWeak` would be wrong.
/// Additions: non-empty path. Callers may add path rules (a sentinel-path refusal,
/// say) - those are endpoint facts, not host policy.
[[nodiscard]] bool mayBeFetched(const QUrl& url, Tier activeTier) noexcept;

/// Tiers a `TierPolicy` may be raised to. Never `Experimental`: the registry has
/// such a host but it is permanently refused, so selecting the tier could only
/// narrow the reachable set to nothing.
[[nodiscard]] constexpr bool isSelectableTier(const Tier tier) noexcept
{
    return tier == Tier::Production || tier == Tier::Staging;
}

/// The active tier: the only mutable policy state in the tree.
///
/// Fail closed by construction - default-constructed is Production, reachable
/// otherwise only through `raiseTo`. Deliberately not thread-safe: it is configured
/// once before requests start, and atomics would invite flipping it mid-flight,
/// the one moment where narrowing the host set strands an in-flight request.
class TierPolicy {
public:
    /// Production. No constructor takes a tier, so no call site can enable staging
    /// by accident.
    TierPolicy() noexcept;

    [[nodiscard]] Tier activeTier() const noexcept { return activeTier_; }

    /// The only mutation. Idempotent for Production. Returns `false` and changes
    /// nothing when the tier is not selectable or the registry has no host at it.
    bool raiseTo(Tier requested) noexcept;

    void resetToProduction() noexcept;

    [[nodiscard]] bool stagingEnabled() const noexcept
    {
        return activeTier_ == Tier::Staging;
    }

    /// A user-facing sentence naming exactly why this URL is refused at
    /// `activeTier`, or empty when permitted.
    ///
    /// The tier is a parameter, not `activeTier_`, so a diagnostics panel can ask
    /// the counterfactual without mutating policy.
    [[nodiscard]] QString describeRefusal(const QUrl& url, Tier activeTier) const;

private:
    Tier activeTier_{Tier::Production};
};

} // namespace vc::suno::hosts
