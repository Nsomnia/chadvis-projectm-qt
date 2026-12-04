#pragma once
// SunoModels.hpp - PODs mirroring the CAPTURED studio-api wire schema ([T1], Burp
// Aug 2026). snake_case names match the JSON keys 1:1. Parsing lives in ClipParser /
// SunoAccountManager and QVariantMap conversion in the QML bridge; these stay PODs.

#include <optional>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include "util/Types.hpp"

namespace vc::suno {

/// One entry of a clip's media_urls array (progressive delivery variants).
struct SunoMediaUrl {
    std::string url;
    std::string content_type; // e.g. "m4a-opus" | "mp3"
    std::string delivery;     // e.g. "progressive"
    std::string encoding;     // optional on the wire
};

struct SunoMetadata {
    std::string prompt;
    std::string tags;
    std::string negative_tags; // optional on the wire
    std::string type;
    std::string lyrics;
    std::string infillLyrics;
    std::string history;
    std::string error_message;
    std::string duration;
    std::string bpm;
    std::string key;
    bool refund_credits{false};
    bool stream{false};
    double weirdness{0.0};
    double style_weight{0.0};
    bool make_instrumental{false};
    std::string model_id;
};

struct SunoClip {
    std::string id;
    std::string title;
    std::string video_url;     // "" until the video render finishes
    std::string audio_url;     // "" until status == "complete"
    std::string image_url;
    std::string image_large_url;
    std::string major_model_version;
    std::string model_name;
    std::string mv;
    std::string display_name;
    std::string handle;
    std::string user_id;
    std::string entity_type;   // "song_schema" on current captures
    std::string status;        // "submitted" | "complete"
    std::string created_at;

    i64 play_count{0};
    i64 upvote_count{0};
    i64 batch_index{0};
    bool allow_comments{true};
    bool is_verified{false};
    bool has_hook{false};
    bool is_persona_root{false};
    bool is_liked{false};
    bool is_trashed{false};
    bool is_public{false};

    // Download-product entitlement, captured on the same object as `media_urls`:
    // whether this account may use Suno's metered DOWNLOAD PRODUCT for this clip.
    // Measured 2026-10-05 over 40 authenticated clips: false in 36, with
    // `download_disabled_reason` set ("remix_contest") on only 4 of them.
    //
    // NOT a veto on the streamed media. Read as one, it refused 36/40 clips before a
    // fetch and killed the play surface: this client plays the progressive asset the
    // account already streams (unsigned, captured CloudFront host), decrypted with
    // the clip's own content key. The meter belongs to
    // `GET /api/download/clip/{id}`, which this client never calls.
    //
    // `std::optional` because a plain bool cannot tell "the server said no" from
    // "the field was absent", and only the former is a lock. Absent reads as no
    // lock; test_DownloadEntitlement.cpp pins both directions.
    std::optional<bool> is_download_unlocked;

    /// Why the server locked it, when it says. Empty means unlocked, or locked with
    /// no stated reason - `is_download_unlocked` disambiguates.
    std::string download_disabled_reason;

    SunoMetadata metadata;

    /// Progressive delivery variants (m4a-opus/mp3); may be empty.
    std::vector<SunoMediaUrl> media_urls;

    bool isStem() const {
        return metadata.type == "gen_stem" || metadata.type == "stem";
    }
};

// GET /api/session/ payload subset

struct SunoUserSummary {
    std::string email;
    std::string username;
    std::string id;
    std::string clerk_id;
    std::string display_name;
    std::string handle;
    std::string avatar_image_url;
    bool is_vip{false};
    i64 total_clips{0};
};

/// max_lengths sub-object of a model entry (character limits).
struct SunoModelLimits {
    i64 title{0};
    i64 prompt{0};
    i64 tags{0};
    i64 negative_tags{0};
    i64 gpt_description_prompt{0};
};

struct SunoModelInfo {
    std::string name;
    std::string external_key;
    std::string major_version;
    std::string description;
    bool can_use{false};
    bool is_default_model{false};
    bool is_default_free_model{false};
    SunoModelLimits max_lengths;
    std::vector<std::string> capabilities;
    std::vector<std::string> features;
    std::vector<std::string> badges;
};

// GET /api/billing/info/ payload subset

struct SunoPlanInfo {
    std::string plan_key;
    std::string name;
    std::string level;
    double monthly_price_usd{0.0};
};

struct SunoBillingInfo {
    i64 credits{0};
    bool is_active{false};
    bool subscription_type{false}; // bool on the wire, yes
    std::string period;            // "month"
    i64 monthly_usage{0};
    i64 monthly_limit{0};
    std::string renews_on;         // ISO date string
    SunoPlanInfo plan;
    i64 credit_pack_count{0};

    // App HAR 2026-11-26 [T1], four more keys on the same body:
    //   subscription_platform "stripe", is_past_due, subscription_anchor,
    //   download_credit_packs [{id, amount, price_amount, price_currency_code}],
    //   visual_credit_packs [same shape]
    //
    // `download_credit_packs` settles a long-hedged question: Suno sells 1/3/5/10
    // downloads at 2.99/8.95/14.95/29.90 USD, so downloads are metered and billed in
    // packs, separately from generation credits. The download product is [T1] now.
    //
    // Recorded, never consumed: these are OFFERS, not balances, and this client never
    // buys one (see the `is_download_unlocked` note above).
    bool is_past_due{false};
    std::string subscription_platform; // "stripe"
    std::string subscription_anchor;   // ISO timestamp the cycle anchors on
    i64 download_pack_offer_count{0};  // size of download_credit_packs
    i64 visual_pack_offer_count{0};    // size of visual_credit_packs

    // `accessible_features` from the same reply: the per-plan entitlement plane, one
    // of seven independent gating planes, previously discarded. Not redundant with
    // credits, plan or any server flag - the three tiers carry genuinely different
    // sets (Premier holds 20; `convert_audio` is Pro-only; Premier adds `studio`), so
    // this is the one plane that can say "your plan does not include this".
    //
    // Raw strings on purpose: server-owned data, not code. A hardcoded list would
    // miss whatever Suno adds next.
    //
    // Measured shape 2026-10-05: a flat array of objects each with one `name`,
    // 20 entries (an earlier secondary summary said 22; the bytes disagreed).
    std::vector<std::string> accessible_features;

    [[nodiscard]] bool hasFeature(std::string_view feature) const;
};

inline bool SunoBillingInfo::hasFeature(const std::string_view feature) const
{
    return std::ranges::any_of(accessible_features, [feature](const std::string& held) {
        return held == feature;
    });
}

} // namespace vc::suno
