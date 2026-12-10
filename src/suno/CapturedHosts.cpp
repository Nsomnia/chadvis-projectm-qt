#include "suno/CapturedHosts.hpp"

#include <QUrl>

#include <array>
#include <format>
#include <string>

namespace vc::suno::hosts {

namespace {

// ── The registry ──
// One named constant per host, so the master table and the per-role/per-tier views
// compose the same objects instead of transcribing the same literals twice.
// registryIsConsistent() proves at compile time that every view row appears in the
// master table with identical fields.
//
// No row without an Evidence grade whose note names the capture it rests on. A bare
// host string here is a host we may send a cookie to.

// Media bodies: the origin captured media_urls[] entries resolved to, and what
// SunoDownloader fetches from. [T1] response values, 2026-09-24 clip objects.
constexpr HostRule kAudiopipe{"audiopipe.suno.ai", Tier::Production, Evidence::Captured,
                              Role::MediaOrigin,
                              "captured media_urls[] origin, 2026-09-24 clip objects"};

// Clerk. [T1] 2026-08-25 Burp export, 13 API items. Naming the host is not an
// invitation to hand-roll the handshake.
constexpr HostRule kAuthSuno{"auth.suno.com", Tier::Production, Evidence::Captured, Role::ClerkAuth,
                             "2026-08-25 Burp export, 13 API items"};

// Artwork. [T1] response fields and direct requests, 2026-09-24. Two hosts, one role:
// neither is interchangeable with a wildcard, and neither permits an unchecked fetch.
constexpr HostRule kCdn1{"cdn1.suno.ai", Tier::Production, Evidence::Captured, Role::ArtworkOrigin,
                         "captured image asset host, 2026-09-24 Burp corpus"};
constexpr HostRule kCdn2{"cdn2.suno.ai", Tier::Production, Evidence::Captured, Role::ArtworkOrigin,
                         "captured image asset host, 2026-09-24 Burp corpus"};

// Captured progressive-media distribution. [T1] response values in clip objects. The
// inventory keeps constructed paths on this host at [LEAD]: host captured, paths not.
constexpr HostRule kCloudFront{"d2lwuy8qc234o3.cloudfront.net", Tier::Production,
                               Evidence::Captured, Role::CloudFront,
                               "captured progressive-media host, clip objects"};

// Known only as a `stream_url` response value from GET /api/realtime/discover; zero
// requests were ever sent to it. Graded ResponseValue so mayReceiveCredential refuses
// it in code - an earlier revision graded it Registered and relied on the note, and a
// note is not a control. Do not downgrade without a captured request to this host.
constexpr HostRule kAbly{"main.realtime.ably.net", Tier::Production,
                         Evidence::ResponseValue, Role::Realtime,
                         "stream_url value from GET /api/realtime/discover; zero requests "
                         "ever sent, so a response value not a captured request host"};

// The primary studio API. [T1] across three capture families: the 2026-08-25 and
// 2026-09-24 Burp exports and the 2026-09-23 browser HAR.
constexpr HostRule kStudioProd{"studio-api-prod.suno.com", Tier::Production,
                               Evidence::Captured, Role::StudioApi,
                               "2026-08-25 Burp capture, plus 2026-09-24 Burp and "
                               "2026-09-23 HAR"};

// ── Staging ──
// Captured, which is why the tier exists as a name. [T1]: request, 200 and body shape
// recorded in DISCLOSURE-staging-api.md, re-confirmed 2026-10-04. §3.1: an
// unauthenticated GET https://studio-api-staging.suno.com/api/session/ returns 200
// with no cookie and no Authorization header.
//
// Two bounds this row must not lose: (1) the same path answers 200 anonymously on
// prod, so this is a shared code path and staging being reachable proves nothing
// special about staging; (2) only that one GET was ever called (plus a HEAD that
// answered 405) - no write route was touched by choice, and whether staging shares
// production's database is unknown. One unauthenticated read of one route is not a
// contract for any other staging path.
constexpr HostRule kStudioStaging{"studio-api-staging.suno.com", Tier::Staging, Evidence::Captured,
                                  Role::StudioApi,
                                  "DISCLOSURE-staging-api.md 3.1, 2026-10-04: unauthenticated "
                                  "GET /api/session/ returns 200; same path is open on prod "
                                  "(shared code path); only that GET was ever called (8.1)"};

// The Orpheus/Modal surface: [LEAD], a bundle string never requested by any capture,
// so it is refused as a credential transport at every tier, permanently. The row
// exists so the refusal is named and renderable rather than a comment someone wires.
constexpr HostRule kOrpheus{"suno-ai--orpheus-prod-web.modal.run", Tier::Experimental,
                            Evidence::Lead, Role::ExperimentalOrchestrator,
                             "bundle string only, never requested by any capture; refused as "
                             "a credential transport at every tier"};

// The direct multipart upload target, [T1] in ENDPOINT-INVENTORY §2.1 on the
// 2026-09-24 request/response and held at SunoEndpoints.hpp:84. Here because
// SunoAudioUploadService reaches it with a hardcoded literal: a registry that omits a
// host the tree contacts is not the single owner it claims to be.
constexpr HostRule kUploadTarget{"suno-uploads.s3.amazonaws.com", Tier::Production,
                                 Evidence::Captured, Role::UploadOrigin,
                                 "2026-09-24 capture, temporary direct multipart upload "
                                 "target"};

// suno.com. Two jobs in one row, and the role is the credential-bearing one: it is the
// browser's API base (/a/api since the 2026-10-24 HAR; unified/library and
// notification/v3 exist only there) and the web origin whose Origin/Referer this
// client imitates. AuthHeaders reads Role::StudioApi before attaching a bearer, so
// this row must carry it. A host gets one row.
constexpr HostRule kSunoWeb{"suno.com", Tier::Production, Evidence::Captured, Role::StudioApi,
                            "2026-10-24 browser HAR: /a/api is the API base for feed/v3, "
                            "unified/library, unified/feed, notification/v3; also the web origin "
                            "whose Origin/Referer this client sends"};

// suno.ai, the alternate web domain (308 to suno.com, checked 2026-10-17).
// Origin/Referer only, never a request target. A bare host, not a wildcard: api.suno.ai
// stays refused.
constexpr HostRule kSunoAi{"suno.ai", Tier::Production, Evidence::Captured, Role::WebApp,
                           "Alternate Suno web domain; 308-redirects to suno.com (checked "
                           "2026-10-17). Origin/Referer only, like suno.com"};

// Alphabetical by host: reviewable and indexable. The static_asserts keep it so.
constexpr std::array<HostRule, 12> kRegistry{
    kAudiopipe,   kAuthSuno, kCdn1,        kCdn2,          kCloudFront,
    kAbly,        kStudioProd, kStudioStaging, kOrpheus,  kUploadTarget,
    kSunoAi,      kSunoWeb,
};

// Per-role and per-tier views: named constants, never repeated literals.
constexpr std::array<HostRule, 1> kMediaOrigins{kAudiopipe};
constexpr std::array<HostRule, 1> kClerkAuthHosts{kAuthSuno};
constexpr std::array<HostRule, 2> kArtworkOrigins{kCdn1, kCdn2};
constexpr std::array<HostRule, 1> kCloudFrontHosts{kCloudFront};
constexpr std::array<HostRule, 1> kWebAppHosts{kSunoAi};
constexpr std::array<HostRule, 1> kRealtimeHosts{kAbly};
constexpr std::array<HostRule, 1> kUploadOrigins{kUploadTarget};
constexpr std::array<HostRule, 3> kStudioApiHosts{kStudioProd, kStudioStaging, kSunoWeb};
constexpr std::array<HostRule, 1> kOrchestratorHosts{kOrpheus};

constexpr std::array<HostRule, 10> kProductionHosts{kAudiopipe, kAuthSuno, kCdn1,
                                                    kCdn2,       kCloudFront, kAbly,
                                                    kStudioProd, kUploadTarget, kSunoAi,
                                                    kSunoWeb};
constexpr std::array<HostRule, 1> kStagingHosts{kStudioStaging};
constexpr std::array<HostRule, 1> kExperimentalHosts{kOrpheus};

/// ASCII case-insensitive equality against a QUrl host. Takes QString so the hot
/// predicate never round-trips through toStdString(), which would heap-allocate on
/// every credential check.
///
/// No trailing-dot handling, deliberately: accepting `host.` would be correct but
/// widening, so it falls through to HostUnknown - the fail-closed answer.
[[nodiscard]] bool equalsFoldedAscii(const std::string_view ascii, const QString& host) noexcept
{
    if (static_cast<std::size_t>(host.size()) != ascii.size()) {
        return false;
    }
    for (qsizetype i = 0; i < host.size(); ++i) {
        const char16_t left = host.at(i).unicode();
        const auto folded =
            (left >= U'A' && left <= U'Z') ? static_cast<char16_t>(left + 32) : left;
        const auto right =
            static_cast<char16_t>(static_cast<unsigned char>(ascii[static_cast<std::size_t>(i)]));
        if (folded != right) {
            return false;
        }
    }
    return true;
}

/// The same fold for two string_views, so `findRule` needs no QString at all. Kept
/// separate so the hot path cannot grow an allocation by accident.
[[nodiscard]] bool equalsFoldedAscii(const std::string_view left,
                                     const std::string_view right) noexcept
{
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
        const auto a = static_cast<unsigned char>(left[i]);
        const auto b = static_cast<unsigned char>(right[i]);
        const auto fold = [](const unsigned char c) noexcept {
            return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + 32) : c;
        };
        if (fold(a) != fold(b)) {
            return false;
        }
    }
    return true;
}

/// Lookup without the QString round-trip, for classifyRefusal.
const HostRule* findRuleForHost(const QString& host) noexcept
{
    for (const auto& row : kRegistry) {
        if (equalsFoldedAscii(row.host, host)) {
            return &row;
        }
    }
    return nullptr;
}

/// Sorted, strictly unique, and every row carries both a grade and a note.
[[nodiscard]] constexpr bool registryIsSortedAndUnique() noexcept
{
    for (std::size_t i = 0; i < kRegistry.size(); ++i) {
        if (kRegistry[i].host.empty() || kRegistry[i].note.empty()) {
            return false;
        }
        if (i > 0 && !(kRegistry[i - 1].host < kRegistry[i].host)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] constexpr bool containsIdentical(const std::span<const HostRule> haystack,
                                               const HostRule& needle) noexcept
{
    for (const auto& row : haystack) {
        if (row.host == needle.host && row.tier == needle.tier &&
            row.evidence == needle.evidence && row.role == needle.role &&
            row.note == needle.note) {
            return true;
        }
    }
    return false;
}

/// Every view row exists in the master table and the views partition it: per-role and
/// per-tier sizes both sum to the registry size. This makes "one host, one row" true.
[[nodiscard]] constexpr bool registryIsConsistent() noexcept
{
    const std::array<std::span<const HostRule>, 9> roleViews{
        kMediaOrigins, kClerkAuthHosts, kArtworkOrigins, kCloudFrontHosts,
        kWebAppHosts,  kRealtimeHosts,  kStudioApiHosts, kOrchestratorHosts,
        kUploadOrigins};
    const std::array<std::span<const HostRule>, 3> tierViews{
        kProductionHosts, kStagingHosts, kExperimentalHosts};

    std::size_t roleTotal = 0;
    for (const auto& view : roleViews) {
        roleTotal += view.size();
        for (const auto& row : view) {
            if (!containsIdentical(kRegistry, row)) {
                return false;
            }
        }
    }
    std::size_t tierTotal = 0;
    for (const auto& view : tierViews) {
        tierTotal += view.size();
        for (const auto& row : view) {
            if (!containsIdentical(kRegistry, row)) {
                return false;
            }
        }
    }
    return roleTotal == kRegistry.size() && tierTotal == kRegistry.size();
}

static_assert(registryIsSortedAndUnique(),
              "kRegistry must stay alphabetical by host, strictly unique, and every row must "
              "carry both an Evidence grade and a note. Tests index this table, and the note is "
              "where an evidence grade explains itself.");
static_assert(registryIsConsistent(),
              "the per-role and per-tier views must partition kRegistry with identical rows. A "
              "host added to kRegistry but not to a view would be unreachable through "
              "hostsForRole/hostsForTier with no diagnostic anywhere.");
static_assert(evidencePermitsCredential(Evidence::Lead) == false,
              "a [LEAD] must never receive a credential (AGENTS.md 1). If this fires the grade "
              "gate was widened, which is a policy decision requiring a capture, not a refactor.");
static_assert(evidencePermitsCredential(Evidence::ResponseValue) == false,
              "a host seen only as a URL inside another host's response must never receive a "
              "credential. No request was ever sent there, so there is no evidence any belongs "
              "there, and the Suno bearer is not ours to hand to third-party realtime "
              "infrastructure. Demoting the gate below this requires a captured request to that "
              "host -- not a refactor, and not a note.");
static_assert(kExperimentalHosts.size() == 1 && !isSelectableTier(Tier::Experimental),
              "Experimental is the one tier with a registry row that TierPolicy may not be "
              "raised to. That is the whole point of the early refusal in "
              "mayReceiveCredential, so the two must not be changed independently.");

/// User-facing sentence per cause, each naming the rule it refuses under. Not
/// `noexcept`: std::format allocates and this runs only on the diagnostic path.
[[nodiscard]] std::string refusalSentence(const QUrl& url, const Refusal refusal,
                                          const Tier activeTier)
{
    const std::string shown = url.toString().toStdString();
    const std::string host = url.host().toStdString();
    const HostRule* rule = findRule(host);
    const char* grade = rule != nullptr ? toString(rule->evidence) : "unknown";
    const char* hostTier = rule != nullptr ? toString(rule->tier) : "unknown";
    const std::string_view note = rule != nullptr ? rule->note : std::string_view{};

    switch (refusal) {
        case Refusal::InvalidUrl:
            return std::format("Refused \"{}\": not a valid absolute URL, and a captured-host "
                               "allowlist cannot be evaluated against a relative or malformed "
                               "target.",
                               shown);
        case Refusal::SchemeNotHttps:
            return std::format("Refused \"{}\": scheme is \"{}\", not https. A credential sent "
                               "over anything else is a credential sent in the clear.",
                               shown, url.scheme().toStdString());
        case Refusal::NonDefaultPort:
            return std::format("Refused \"{}\": port {} is neither the default port nor 443. A "
                               "non-default port is a different origin, and no capture ever "
                               "observed a credential sent there.",
                               shown, static_cast<int>(url.port()));
        case Refusal::UserInfoPresent:
            return std::format("Refused \"{}\": the URL carries userinfo. Captured Suno URLs "
                               "never do, and userinfo in an absolute URL is the classic way to "
                               "make a host look like something it is not.",
                               shown);
        case Refusal::HostUnknown:
            return std::format("Refused \"{}\": host \"{}\" is not in the captured-host registry. "
                               "AGENTS.md 1 fails closed on any host absent from a captured "
                               "allowlist - add it only alongside the capture that names it.",
                               shown, host);
        case Refusal::ExperimentalRefused:
            // Permanent, unlike a tier mismatch: "tier not permitted" would invite a user to
            // enable staging and then conclude the client is broken.
            return std::format("Refused \"{}\": host \"{}\" is an experimental surface graded "
                               "\"{}\" and is never permitted to receive a credential, at any "
                               "tier. It appears only as a string in a shipped bundle and was "
                               "never requested by any capture, so there is no evidence for a "
                               "session there.",
                               shown, host, grade);
        case Refusal::TierNotPermitted:
            return std::format("Refused \"{}\": host \"{}\" is a {} host and the active tier is "
                               "{}. Tier matching is exact, so enabling staging narrows the "
                               "reachable host set to staging rather than adding to production.",
                               shown, host, hostTier, toString(activeTier));
        case Refusal::EvidenceTooWeak:
            return std::format("Refused \"{}\": host \"{}\" is graded \"{}\" - {}. A lead is a "
                               "string in a bundle, never a captured request, and AGENTS.md 1 "
                               "forbids wiring it.",
                               shown, host, grade, note);
    }
    return std::format("Refused \"{}\": no policy detail available for this refusal.", shown);
}

} // namespace

std::span<const HostRule> hostRegistry() noexcept
{
    return std::span<const HostRule>(kRegistry);
}

std::span<const HostRule> hostsForRole(const Role role) noexcept
{
    switch (role) {
        case Role::StudioApi: return std::span<const HostRule>(kStudioApiHosts);
        case Role::ClerkAuth: return std::span<const HostRule>(kClerkAuthHosts);
        case Role::MediaOrigin: return std::span<const HostRule>(kMediaOrigins);
        case Role::ArtworkOrigin: return std::span<const HostRule>(kArtworkOrigins);
        case Role::CloudFront: return std::span<const HostRule>(kCloudFrontHosts);
        case Role::WebApp: return std::span<const HostRule>(kWebAppHosts);
        case Role::Realtime: return std::span<const HostRule>(kRealtimeHosts);
        case Role::UploadOrigin: return std::span<const HostRule>(kUploadOrigins);
        case Role::ExperimentalOrchestrator:
            return std::span<const HostRule>(kOrchestratorHosts);
    }
    return {};
}

std::span<const HostRule> hostsForTier(const Tier tier) noexcept
{
    switch (tier) {
        case Tier::Production: return std::span<const HostRule>(kProductionHosts);
        case Tier::Staging: return std::span<const HostRule>(kStagingHosts);
        case Tier::Experimental: return std::span<const HostRule>(kExperimentalHosts);
    }
    return {};
}

const HostRule* findRule(const std::string_view host) noexcept
{
    for (const auto& row : kRegistry) {
        if (equalsFoldedAscii(row.host, host)) {
            return &row;
        }
    }
    return nullptr;
}

std::optional<Refusal> classifyRefusal(const QUrl& url, const Tier activeTier) noexcept
{
    if (!url.isValid() || url.isRelative()) {
        return Refusal::InvalidUrl;
    }
    if (url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0) {
        return Refusal::SchemeNotHttps;
    }
// QUrl::port() is **int** in Qt 6 and returns -1 for the default port. Do not narrow
// it to a 16-bit type: a port >= 32768 would wrap negative, take the `port() < 0`
// branch, and silently allow a credential to a captured host on an attacker-chosen
// port. test_CapturedHosts.cpp pins 40000 and 65535 as refused.
if (!(url.port() < 0 || url.port() == 443)) {
    return Refusal::NonDefaultPort;
}
    if (!url.userInfo().isEmpty()) {
        return Refusal::UserInfoPresent;
    }

    const HostRule* rule = findRuleForHost(url.host());
    if (rule == nullptr) {
        return Refusal::HostUnknown;
    }

    // Experimental is refused before the tier comparison, permanently: no tier,
    // including a future one, permits a credential to a host known only from a bundle
    // string. Its own Refusal so diagnostics say "never", not "not at this tier".
    if (rule->tier == Tier::Experimental) {
        return Refusal::ExperimentalRefused;
    }

    // Exact match, deliberately: a Production host is reachable only while the active
    // tier is Production, a Staging host only while it is Staging.
    if (rule->tier != activeTier) {
        return Refusal::TierNotPermitted;
    }

    if (!evidencePermitsCredential(rule->evidence)) {
        return Refusal::EvidenceTooWeak;
    }
    return std::nullopt;
}

bool mayReceiveCredential(const QUrl& url, const Tier activeTier) noexcept
{
    return !classifyRefusal(url, activeTier).has_value();
}

// Internal: the header exposes only the boolean, because an anonymous fetch has no
// distinct refusal vocabulary worth a second public enum.
static std::optional<Refusal> classifyFetchRefusal(const QUrl& url, Tier activeTier) noexcept;

bool mayBeFetched(const QUrl& url, const Tier activeTier) noexcept
{
    // Not a reuse of classifyRefusal: its final branch is the whole difference between
    // the two questions, and ignoring its answer would be a predicate whose name lies.
    return !classifyFetchRefusal(url, activeTier).has_value();
}

static std::optional<Refusal> classifyFetchRefusal(const QUrl& url, const Tier activeTier) noexcept
{
    // Valid, absolute, https, default port, no userinfo, known host, not Experimental,
    // tier matches.
    //
    // The evidence grade is deliberately absent: every host these call sites reach is
    // graded Captured today, so nothing changes now - and grading on credential
    // evidence would refuse artwork the user can plainly see.
    if (!url.isValid() || url.isRelative()) {
        return Refusal::InvalidUrl;
    }
    if (url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0) {
        return Refusal::SchemeNotHttps;
    }
    if (!(url.port() < 0 || url.port() == 443)) {
        return Refusal::NonDefaultPort;
    }
    if (!url.userInfo().isEmpty()) {
        return Refusal::UserInfoPresent;
    }

    const HostRule* rule = findRuleForHost(url.host());
    if (rule == nullptr) {
        return Refusal::HostUnknown;
    }
    if (rule->tier == Tier::Experimental) {
        return Refusal::ExperimentalRefused;
    }
    if (rule->tier != activeTier) {
        return Refusal::TierNotPermitted;
    }
    if (url.path().isEmpty()) {
        return Refusal::InvalidUrl;
    }
    return std::nullopt;
}

TierPolicy::TierPolicy() noexcept
    : activeTier_(Tier::Production)
{
}

bool TierPolicy::raiseTo(const Tier requested) noexcept
{
    if (!isSelectableTier(requested)) {
        return false;
    }
    // A tier with no registry host could only refuse everything, since matching is
    // exact. Refusing here beats reporting success and reaching nothing.
    if (hostsForTier(requested).empty()) {
        return false;
    }
    activeTier_ = requested;
    return true;
}

void TierPolicy::resetToProduction() noexcept
{
    activeTier_ = Tier::Production;
}

QString TierPolicy::describeRefusal(const QUrl& url, const Tier activeTier) const
{
    const std::optional<Refusal> refusal = classifyRefusal(url, activeTier);
    if (!refusal.has_value()) {
        return {};
    }
    return QString::fromStdString(refusalSentence(url, *refusal, activeTier));
}

} // namespace vc::suno::hosts
