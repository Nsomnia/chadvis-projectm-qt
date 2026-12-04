#pragma once
// SunoEndpoints.hpp - the single source of truth for every Suno URL we hit.
//
// Evidence labels: [T1] observed in a real capture; [LEAD] recon/constructed path
// only. Captures referenced below, by short name:
//   Burp    2026-08-25 Burp export (auth + studio-api hosts); extracts in docs/
//   HAR-11  2026-11-05/06 signed-in full-API browser HAR (508 requests). Turned the
//           Studio mutation set live and found upload -> stem -> persona
//   persona 2026-11-06 signed-in persona/voice HAR. Voice verification, Listen for
//           Credits, the cover-art image id space
//   UI-07   2026-11-06/07 signed-in walk of /me. Library tabs, trash, playlist
//           trash/recover, persona edit, create modes, upload chain, flags 401
//   app     2026-11-26 iOS app HAR (`Suno/534`, `iOS 1.98.0-534`)
//
// Studio-api paths are relative to API_BASE and MUST NOT start with /api.

#include <QString>
#include <string_view>

namespace vc::suno {

/// std::string_view endpoint constant -> QString, without the fromUtf8/data()/size()
/// boilerplate repeated at every call site.
inline QString qstr(std::string_view sv) {
    return QString::fromUtf8(sv.data(), static_cast<qsizetype>(sv.size()));
}

} // namespace vc::suno

// Top-level block: writing vc::suno::endpoints INSIDE namespace vc::suno would
// create vc::suno::vc::suno::endpoints and leave the outer namespace unclosed.
namespace vc::suno::endpoints {

// ── Base URLs ──
// `studio-api-prod` is a live alias, not a dead host: route-probe with this app's
// bearer gets byte-identical 200s from both bases for feed/v3 and unified/explore.
// The browser moved to suno.com/a/api on 2026-10-24, and unified/library and
// notification/v3 exist only there, so this base follows the browser.
constexpr std::string_view API_BASE = "https://suno.com/a/api"; // [T1]
constexpr std::string_view MODAL_BASE = "https://suno-ai--orpheus-prod-web.modal.run"; // [LEAD]
constexpr std::string_view CDN_BASE = "https://cdn1.suno.ai"; // [T1]
// HAR-11: cdn2 served 592 requests to cdn1's 65 - artwork, images and the m4a
// bodies. Prefer the URL the API returned; these bases are fallbacks only.
constexpr std::string_view CDN2_BASE = "https://cdn2.suno.ai"; // [T1]
constexpr std::string_view CDN_CLOUDFRONT_BASE = "https://d2lwuy8qc234o3.cloudfront.net"; // [T1]
constexpr std::string_view WEB_BASE = "https://suno.com"; // [T1]
// Static app assets (favicons, persona-shape.svg, sil-100.mp3). Cache only.
constexpr std::string_view STATIC_BASE = "https://cdn-o.suno.com"; // [T1]

// Clerk auth endpoints/versions live in suno/auth/ClerkAuthClient.hpp.

// ── Studio API: Generation ──
constexpr std::string_view GENERATE = "/generate/v2-web/"; // [T1] POST
constexpr std::string_view CAPTCHA_CHECK = "/c/check"; // [T1] POST
constexpr std::string_view COWRITE_LYRICS = "/generate/cowrite-lyrics/"; // [T1] POST
// persona HAR: returns `[]` for this account. Empty is a valid answer.
constexpr std::string_view COWRITE_LYRICS_MODELS = "/generate/cowrite-lyrics/models/"; // [T1] GET

// ── Studio API: Generation follow-up (per-clip writes) ──
// HAR-11, all captured 200s with bodies. Captured shapes:
//   listen_milestone  {"milestone":"5s"|"30s"|"60s"}   playback telemetry
//   increment_play    {"sample_factor":1}              play counter
//   update_reaction   {"reaction":"LIKE"|"DISLIKE"|null,"recommendation_metadata":{}}
//   set_metadata      {"title":…,"image_url":…,"is_audio_upload_tos_accepted":bool}
//   set_audio_desc    {"gemini_description_accepted":true,
//                      "audio_content_types":["Song Demo","Voice","Sample"]}
// set_metadata and update_reaction_type return the full clip/state
// (ENDPOINT-INVENTORY §5.13). The telemetry pair is fire-and-forget; this client
// does not call it.
constexpr std::string_view GEN_LISTEN_MILESTONE = "/gen/{}/listen_milestone"; // [T1] POST
constexpr std::string_view GEN_INCREMENT_PLAY_COUNT = "/gen/{}/increment_play_count/v2"; // [T1] POST
constexpr std::string_view GEN_UPDATE_REACTION_TYPE = "/gen/{}/update_reaction_type/"; // [T1] POST
constexpr std::string_view GEN_SET_METADATA = "/gen/{}/set_metadata/"; // [T1] POST
constexpr std::string_view GEN_SET_AUDIO_DESCRIPTION = "/gen/{}/set_audio_description"; // [T1] POST

// ── Studio API: Lyrics / analysis ──
// Burp, aligned-lyrics-v2.md. The WAV paths are LEAD.
constexpr std::string_view ALIGNED_LYRICS = "/gen/{}/aligned_lyrics/v2/"; // [T1] GET
constexpr std::string_view DOWNBEATS_STREAMING = "/gen/{}/downbeats_streaming/v2"; // [T1] POST
constexpr std::string_view WAVEFORM_AGGREGATES = "/gen/{}/waveform-aggregates"; // [T1] GET
constexpr std::string_view CONVERT_WAV = "/gen/{}/convert_wav/"; // [LEAD] POST
constexpr std::string_view WAV_FILE = "/gen/{}/wav_file/"; // [LEAD] GET

// ── Studio API: Lyrics projects / prompts ──
constexpr std::string_view LYRICS_PROJECTS = "/lyrics-projects"; // [T1] GET/POST
constexpr std::string_view LYRICS_PROJECTS_FLUSH = "/lyrics-projects/{}/flush"; // [T1] POST
// HAR-11: DELETE answers 204 with an empty body, so success has no shape to parse.
// The only captured DELETE verb in the corpus.
constexpr std::string_view LYRICS_PROJECTS_BY_ID = "/lyrics-projects/{}"; // [T1] DELETE
constexpr std::string_view PROMPTS_V2 = "/prompts/v2"; // [T1] GET/POST
constexpr std::string_view PROMPTS_SUGGESTIONS = "/prompts/suggestions"; // [T1] GET
constexpr std::string_view PROMPTS_UPSAMPLE = "/prompts/upsample"; // [T1] POST
constexpr std::string_view LYRICISTS = "/lyricists"; // [T1] GET

// ── Studio API: Library / Feed ──
constexpr std::string_view LIBRARY_FEED = "/feed/v3"; // [T1] POST
// HAR-11 filter vocabulary (23 keys, all inside `filters`): disliked, public,
// trashed, unlocked, upload, fullSong, persona {presence, personaId},
// user {presence, userId}, workspace {presence, workspaceId} ("default" is the
// fallback), stem/stemComplement {presence}, fromStudioProject {presence},
// sort {sortBy ∈ upvote_count|created_at, sortDirection ∈ asc|desc}.
// Values are the STRINGS "True"/"False". Paging is a cursor: last clip id as
// `cursor` with `limit` (20 observed).
constexpr std::string_view UNIFIED_FEED = "/unified/feed"; // [T1] POST
// persona HAR: the listing the /me page calls. Body
// {"cursor":null,"customization":{"include_synthetic":true}}; response
// {feeds:[{feed_id:"library_playlists", feed_title, feed_direct_link, items[]}]} -
// nested feeds, not a flat clip list. `page_size` is ignored.
constexpr std::string_view UNIFIED_LIBRARY = "/unified/library"; // [T1] POST
constexpr std::string_view UNIFIED_HOMEPAGE = "/unified/homepage";
// Verified live 2026-10-24 as /unified/explore. Only an OPTIONS preflight for
// /unified/homepage/explore was ever seen, so do not switch this without a
// request/response.
constexpr std::string_view UNIFIED_EXPLORE = "/unified/explore";
// Explore/search routes, [T1] 2026-11-08 (ENDPOINT-INVENTORY §4.5). Field names and
// types only: no observed value for suggestion_size, content_size, completion_method.
constexpr std::string_view SEARCH_SUGGEST = "/unified/search/suggest"; // [T1] POST
constexpr std::string_view SEARCH_OMNISEARCH = "/unified/search/omnisearch"; // [T1] POST
constexpr std::string_view SOCIAL_FOLLOWING_FEED = "/social/following-feed";
constexpr std::string_view NOTIFICATION_V2_READ = "/notification/v2/read";
constexpr std::string_view NOTIFICATION_V2_CLEAR_BADGE = "/notification/v2/clear-badge"; // [T1] POST
constexpr std::string_view UPLOADS_AUDIO = "/uploads/audio/";
constexpr std::string_view AUDIO_UPLOAD_STORAGE_HOST = "suno-uploads.s3.amazonaws.com";
constexpr std::string_view UPLOADS_AUDIO_UPLOAD_FINISH = "/uploads/audio/{}/upload-finish/"; // [T1] POST
constexpr std::string_view SESSION = "/session/"; // [T1] GET
constexpr std::string_view SESSION_CATALOG = "/session/"; // [T1] alias for SESSION

// ── Studio API: Audio upload -> stem -> persona chain ──
// HAR-11. The chain behind "upload your own audio" for cover/mashup/inspiration:
//   1. POST /uploads/audio/ {"extension":"wav","upload_type":"audio_recording"}
//      -> {id, url, fields, is_file_uploaded}   direct S3 POST target
//   2. POST <url> multipart, `fields` verbatim -> 204
//   3. POST /uploads/audio/{id}/initialize-clip/ {"user_reviewed_tags":true}
//      -> {clip_id, rights_clearance_available}
//   4. POST /uploads/audio/{id}/upload-finish/
//      {"upload_type":…, "upload_filename":…, "agreed_to_vip_upload_terms":bool}
//   5. POST /clip/{clip_id}/vox-stem {"vocal_start_s","vocal_end_s"}
//      -> {id, status, source_clip_id, vocal_start_s, vocal_end_s}
//   6. poll GET /processed_clip/{pack_id} -> same keys plus `vocal_audio_url`
//   7. POST /persona/create/ with root_clip_id + vox_audio_id + vocal range
//
// `upload_type` observed: "audio_recording", "file_upload" (UI-07, a picked MP3).
// `rights_clearance_available:false` is a real answer (UI-07 sine probe): branch on
// it, do not treat it as an error. `upload-finish/` answers `{}` on 200, so success
// has no shape to parse and must be inferred from the status alone.
constexpr std::string_view UPLOADS_AUDIO_INITIALIZE_CLIP = "/uploads/audio/{}/initialize-clip/"; // [T1] POST
constexpr std::string_view PROCESSED_UPLOAD_STORAGE_HOST = "suno-data-uploads.s3.amazonaws.com";
constexpr std::string_view CLIP_VOX_STEM = "/clip/{}/vox-stem"; // [T1] POST
constexpr std::string_view PROCESSED_CLIP = "/processed_clip/{}"; // [T1] GET, poll
constexpr std::string_view PROCESSED_CLIP_WAVEFORM_AGGREGATES = "/processed_clip/{}/waveform-aggregates"; // [T1] GET

// ── Studio API: Clip read ──
// HAR-11: one clip, no feed envelope, the same schema minus paging (40 keys). Use it
// for a share/deep-link resolve; the feed stays the paged path.
constexpr std::string_view CLIP_BY_ID = "/clip/{}"; // [T1] GET

// ── Studio API: Playlists ──
constexpr std::string_view PLAYLIST_ME = "/playlist/me"; // [T1] GET
// Verified read, probe 2026-10-26: GET /playlist/{id}/?page=1 -> 200, playlist
// object at top level, `playlist_clips[] = {clip, relative_index, created_at}`.
// Paging is 1-based with NO `has_more`: past the end is a 200 with an empty
// `playlist_clips`, so finished means an empty array or
// current_page * page_size >= num_total_results. The slash before `?page=` is
// captured - do not tidy it away. Owner: SunoPlaylistService.
constexpr std::string_view PLAYLIST_BY_ID = "/playlist/{}"; // [T1] GET

// HAR-11 + §5.13, the playlist write set:
//   POST /playlist/create/       {name, description} -> full playlist object
//   POST /playlist/trash/        {"playlist_id":…} FLAT -> 204, empty body
//   POST /playlist/set_metadata/ {playlist_id, name, description}
//   PATCH /playlist/v2/{id}      {"metadata":{"name","is_public"},
//                                 "bio":{"description"}} -> 200 playlist
// The PATCH is the only captured PATCH verb and the modern edit path;
// set_metadata is the older POST twin returning a thinner object. Trash's FLAT
// body is load-bearing: the nested variant answers 422.
constexpr std::string_view PLAYLIST_CREATE = "/playlist/create/"; // [T1] POST
constexpr std::string_view PLAYLIST_TRASH = "/playlist/trash/"; // [T1] POST -> 204
constexpr std::string_view PLAYLIST_V2_BY_ID = "/playlist/v2/{}"; // [T1] PATCH
// Two trash routes, different contracts. Use this one:
//   POST /playlist/v2/{id}/trash {"undo":false}
//        -> 200 {success:true, updated_fields:["is_trashed"], errors:{}}
//   POST /playlist/trash/        {"playlist_id":…} -> 204, empty body
// v2 reports per-field outcome; the legacy route returns nothing, so a partial write
// is indistinguishable from success. {"undo":true} is the un-trash spelling and is
// UNTESTED - do not ship it without a capture.
constexpr std::string_view PLAYLIST_V2_TRASH = "/playlist/v2/{}/trash"; // [T1] POST

// ── Studio API: Library & playlist MUTATIONS ──
// [T1] REQUEST contracts only, recovered 2026-09-30 from server validation errors.
// Read ENDPOINT-INVENTORY §5.9 (master) and §1.5 (why bodies stay flat) first.
//
//   1. NO SUCCESS RESPONSE BODY WAS EVER CAPTURED below. Every observed response is
//      a rejection, so treat 2xx as "accepted, shape unverified" and assert no
//      returned field. SunoLibraryMutations reads exactly one key: `detail`, on
//      failure only.
//   2. A required-field list is a MINIMUM. Absence of a key does not mean the
//      server rejects it.
constexpr std::string_view GEN_SET_VISIBILITY = "/gen/{}/set_visibility/"; // [T1] POST
constexpr std::string_view GEN_UPDATE_FEEDBACK_STATE = "/gen/{}/update_feedback_state/"; // [T1] POST
constexpr std::string_view CLIP_TOGGLE_REMIXES = "/clips/{}/toggle_remixes/"; // [T1] POST
// Captured WITHOUT a trailing slash, reproduced exactly. A trailing slash is a
// different path and no capture shows which the router accepts, so "tidying" it
// would be an unevidenced guess.
constexpr std::string_view CLIP_TOGGLE_SHOW_REMIXES = "/clips/{}/toggle_show_remixes"; // [T1] POST
constexpr std::string_view SHARE_LINK = "/share/link"; // [T1] POST
constexpr std::string_view PLAYLIST_SET_METADATA = "/playlist/set_metadata"; // [T1] POST
constexpr std::string_view PLAYLIST_UPDATE_CLIPS = "/playlist/update_clips/"; // [T1] POST
constexpr std::string_view PLAYLIST_V2_TRACKS_ADD = "/playlist/v2/{}/tracks/add"; // [T1] POST
constexpr std::string_view PLAYLIST_V2_TRACKS_REMOVE = "/playlist/v2/{}/tracks/remove"; // [T1] POST
constexpr std::string_view PLAYLIST_V2_TRACKS_REORDER =
        "/playlist/v2/{}/tracks/reorder-by-index"; // [T1] POST
constexpr std::string_view PLAYLIST_V2_COVER_IMAGE = "/playlist/v2/{}/cover-image"; // [T1] POST

// ── Deliberately ABSENT from the mutation set above ──
// Named so nobody "completes" the list from a bundle string:
//   * LIKE/UNLIKE as a path: no /toggle_like exists in any capture. HAR-11 found
//     the real mechanism - GEN_UPDATE_REACTION_TYPE with
//     {"reaction":"LIKE"|"DISLIKE"|null}. A like is a reaction write, never an
//     invented toggle.
//   * CLIP TRASH/RESTORE: UI-07 captured `POST /a/api/gen/trash`
//     {"trash":false,"clip_ids":[…]} -> {"ids":[…],"is_trashed":false}
//     (trash:true is the twin). GEN_TRASH is the constant, ClipTrashRestore the
//     verb. `POST /a/api/clips/delete/` answered 404.
//   * PLAYLIST REORDER-BY-ID (only tracks/reorder-by-index is captured),
//     set_visibility variants beyond the captured `is_public` boolean, and
//     custom-model TRAINING / VOICE-CLONE writes.
// Cleared 2026-11-06 by HAR-11: playlist create/trash/edit, set_metadata,
// update_reaction_type, persona creation.
// If a capture lands for the rest, add the constant HERE with its label - never in
// the calling file - and add the verb to SunoLibraryMutations with the same
// request/response discipline the existing eleven carry.

// ── Studio API: Billing ──
constexpr std::string_view BILLING_INFO = "/billing/info/"; // [T1] GET
constexpr std::string_view BILLING_ELIGIBLE_DISCOUNTS = "/billing/eligible-discounts"; // [T1] GET
constexpr std::string_view BILLING_USAGE_PLANS = "/billing/usage-plans"; // [T1] GET
constexpr std::string_view BILLING_USAGE_PLAN_COMPARISON = "/billing/usage-plan-web-table-comparison/"; // [T1] GET
constexpr std::string_view BILLING_USAGE_PLAN_FAQ = "/billing/usage-plan-faq/"; // [T1] GET
constexpr std::string_view BILLING_USAGE_PLAN_DESCRIPTIONS = "/billing/usage-plan-descriptions/"; // [T1] GET
constexpr std::string_view BILLING_AUTO_RELOAD_NUDGE_CHECK = "/billing/auto-reload/nudge-check"; // [T1] POST
constexpr std::string_view BILLING_CONVERSION_TRACKING = "/billing/conversion-tracking"; // [T1] GET

// ── Studio API: User / Profile / Account ──
constexpr std::string_view USER_CONFIG = "/user/user_config/"; // [T1] POST
constexpr std::string_view USER_TOS_ACCEPTANCE = "/user/tos_acceptance"; // [T1] GET
constexpr std::string_view USER_GET_SESSION_ID = "/user/get_user_session_id/"; // [T1] GET
constexpr std::string_view USER_METADATA = "/user/metadata"; // [T1] GET
constexpr std::string_view PROFILES_INFO = "/profiles/{}/info"; // [T1] GET
constexpr std::string_view PROFILES_PINNED_CLIPS = "/profiles/pinned-clips"; // [T1] GET
constexpr std::string_view ONBOARDING_CURRENT = "/onboarding/current"; // [T1] GET

// ── Studio API: Projects ──
constexpr std::string_view PROJECT_DEFAULT = "/project/default"; // [T1] GET
constexpr std::string_view PROJECT_ME = "/project/me"; // [T1] GET
constexpr std::string_view PROJECT_BY_ID = "/project/{}"; // [T1] GET
constexpr std::string_view PROJECT_PINNED_CLIPS = "/project/default/pinned-clips"; // [T1] GET
// HAR-11: a workspace is a project with its own pin read and clip membership write;
// `default` is only one project id.
constexpr std::string_view PROJECT_PINNED_CLIPS_BY_ID = "/project/{}/pinned-clips"; // [T1] GET
// {"update_type":"add","metadata":{"clip_ids":[…]}} -> 204, empty body. Nests under
// `metadata` unlike the flat playlist writes; `remove` is the untested twin.
constexpr std::string_view PROJECT_CLIPS = "/project/{}/clips"; // [T1] POST -> 204

// ── Studio API: Clips / relations ──
constexpr std::string_view CLIP_ATTRIBUTION = "/clips/{}/attribution"; // [T1] GET
constexpr std::string_view CLIP_PARENT = "/clips/parent"; // [T1] GET
constexpr std::string_view CLIP_REMIXES = "/clips/remixes"; // [T1] GET
constexpr std::string_view CLIP_REMIXES_COUNT = "/clips/remixes/count"; // [T1] GET
constexpr std::string_view CLIP_GET_SIMILAR = "/clips/get_similar/"; // [T1] GET
constexpr std::string_view CLIP_GET_SONGS_BY_IDS = "/clips/get_songs_by_ids"; // [T1] GET
constexpr std::string_view GEN_COMMENTS = "/gen/{}/comments"; // [T1] GET

// ── Studio API: Video generation ──
// Burp video-render-status.md; the `video_gen` image family is HAR-11 - Suno's
// cover-art generator, the likely source of a generated playlist/album image.
constexpr std::string_view VIDEO_GENERATE_STATUS = "/video/generate/{}/status/"; // [T1] GET
constexpr std::string_view VIDEO_GEN_PENDING_BATCHES = "/video_gen/pending_batches"; // [T1] POST
constexpr std::string_view VIDEO_GEN_MODEL_CONFIGS = "/video_gen/model-configs"; // [T1] GET
constexpr std::string_view VIDEO_GEN_COST_IMAGE = "/video_gen/cost/image"; // [T1] POST
constexpr std::string_view VIDEO_GEN_HISTORY = "/video_gen/history"; // [T1] POST
constexpr std::string_view VIDEO_GEN_IMAGE_GENERATE = "/video_gen/image/generate"; // [T1] POST
constexpr std::string_view VIDEO_GEN_POLL_BATCHES = "/video_gen/poll_batches"; // [T1] POST
// persona HAR: 204, empty body. One shape covers every entity type, unused fields
// sent as null:
//   {"entity_type":"video","entity_id":…,"action":"seen","batch_id":null,
//    "clip_id":null,"watch_ms":null,"surface":null,"cover_art_session_id":null}
// Only "seen" was observed; watch_ms and cover_art_session_id are untested slots.
constexpr std::string_view VIDEO_GEN_ACTION = "/video_gen/action"; // [T1] POST -> 204
// Single-image cover-art generator (distinct from image/generate's batches).
// {prompt} -> {image_url, image_s3_id, upload_id}. `image_s3_id` is the id
// playlist/v2/{id}/cover-image expects - this route is where that id space comes from.
constexpr std::string_view GEN_PROMPT_IMAGE = "/gen/prompt_image/"; // [T1] POST

// ── Studio API: Persona ──
// HAR-11: this family was [LEAD] until the capture. Reads are idempotent and safe to
// wire first; create/ spends credits and needs the failure discipline. Create body:
// {root_clip_id, name, description, is_public, persona_type, vox_audio_id,
//  vocal_start_s, vocal_end_s, user_input_styles, clips:[…]} - some optional.
// `vox_audio_id` is a processED clip id (the vocal stem), not a gen id.
constexpr std::string_view PERSONA_GET = "/persona/get-persona/{}/"; // [T1] GET
constexpr std::string_view PERSONA_LIST = "/persona/get-personas/"; // [T1] GET
constexpr std::string_view PERSONA_CREATE = "/persona/create/"; // [T1] POST

// ── Studio API: Voice verification (persona voice chain) ──
// persona HAR, the write half T0349 called capture-gated:
//   1. GET /voice-verification/phrase/ -> {phrase_id, phrase_text}
//   2. POST /processed_clip/voice-vox-stem
//        {"upload_id":…, "recording_type":"verification"}
//        -> {id, status:"submitted", voice_recording_id, …}
//      or a timed slice: {"upload_id":…, "vocal_start_s":0, "vocal_end_s":39.48}
//   3. POST /voice-verification/
//        {"voice_recording_id":…, "verification_recording_id":…, "phrase_id":…}
//   4. GET /voice-verification/{id}: poll until status "approved" (the only observed
//      terminal value), plus `verification_prompt_text`.
//
// Two stem extractors, NOT interchangeable: voice-vox-stem takes an UPLOAD id (this
// chain); /clip/{id}/vox-stem takes a GEN clip id. Passing the wrong id kind is a
// 404/422, not a fallback.
constexpr std::string_view PROCESSED_CLIP_VOICE_VOX_STEM = "/processed_clip/voice-vox-stem"; // [T1] POST
constexpr std::string_view VOICE_VERIFICATION_PHRASE = "/voice-verification/phrase/"; // [T1] GET
constexpr std::string_view VOICE_VERIFICATION_CREATE = "/voice-verification/"; // [T1] POST
constexpr std::string_view VOICE_VERIFICATION_BY_ID = "/voice-verification/{}"; // [T1] GET, poll

// ── Studio API: Rights ──
// The PLAYBACK licence, exercised live 2026-10-22. The site's service worker calls it
// on every clip start, at most once per second, and caches the key for an hour. Not
// the metered download product (`/api/download/clip/`), which this client never
// calls. Wired at SunoClient::requestContentKey.
constexpr std::string_view MANGO_RIGHTS = "/mango/rights"; // [T1] POST

// ── Deliberately NOT wired: Suno's download product ──
// `GET /api/download/clip/{clip_id}?format=mp3` returns a `status` and, when ready,
// a `download_url`; the site's Download button and "download credits" upsell sit on
// it. It is the METERED route. This client instead fetches the progressive asset the
// account already streams and decrypts it locally (MANGO_RIGHTS + MangoCrypto), the
// path the site's own player uses. Do not add these constants: it would spend the
// allowance the streaming path exists to avoid.

// ── Studio API: Notifications ──
// The browser lists on v3 and counts/mutates on v2 (25 v3 list calls alongside 25 v2
// badge-count calls in one session). There is no v3 badge route.
constexpr std::string_view NOTIFICATION_V3 = "/notification/v3"; // [T1] GET
constexpr std::string_view NOTIFICATION_V2 = "/notification/v2"; // [T1] GET
constexpr std::string_view NOTIFICATION_BADGE_COUNT = "/notification/v2/badge-count"; // [T1] GET

// ── Studio API: Custom Models ──
constexpr std::string_view CUSTOM_MODEL_PENDING = "/custom-model/pending/"; // [T1] GET
// HAR-11: the model catalogue, and the only place the server says what a model can
// DO. Response {generation_config, items}; generation_config =
// {major_version, capabilities, allowed_condition_combinations, max_lengths}.
// Captured capabilities (18) include generate, extend, upload_extend, cover,
// cover_extend, artist_cover, artist_extend, infill, cover_infill,
// playlist_condition, underpainting, overpainting, vox, vox_extend. This is the
// authoritative answer to "which model can do a cover/mashup/upload-extend", and
// `allowed_condition_combinations` is the real constraint on chaining modes. Read it
// before hard-coding a mode list anywhere.
constexpr std::string_view CUSTOM_MODEL_SHARED = "/custom-model/shared"; // [T1] GET

// ── Studio API: Personalization ──
constexpr std::string_view PERSONALIZATION_MEMORY = "/personalization/memory"; // [T1] GET
constexpr std::string_view PERSONALIZATION_SETTINGS = "/personalization/settings"; // [T1] GET

// ── Studio API: Prompts (legacy) ──
// Recon-only; retained for source compatibility.
constexpr std::string_view PROMPTS = "/prompts/"; // [LEAD]

// ── Studio API: Contests ──
constexpr std::string_view CONTESTS = "/contests/"; // [T1] GET

// ── Studio API: Music Player ──
constexpr std::string_view MUSIC_PLAYER_PLAYBAR_STATE = "/music_player/playbar_state"; // [T1] GET/POST

// ── Studio API: Modals ──
constexpr std::string_view MODALS = "/modals"; // [T1] GET

// ── Studio API: Statsig / Orpheus ──
constexpr std::string_view STATSIG_EXPERIMENT = "/statsig/experiment/"; // [T1] POST

// ── Studio API: CMS Nudges ──
constexpr std::string_view CMS_NUDGES_PUBLISH = "/cms/nudges/publish-nudge"; // [T1] GET
constexpr std::string_view CMS_NUDGES_SHARE = "/cms/nudges/share-nudge"; // [T1] GET
// HAR-11: CMS-driven cover-art prompt suggestions. Read-only and free, the natural
// prompt source for a generated playlist/album image.
// {items:[{slug, label, prompt}]}, label/prompt are objects.
constexpr std::string_view CMS_COVER_ART_SUGGESTIONS = "/cms/cover-art-suggestions"; // [T1] GET

// ── Studio API: Sharing ──
constexpr std::string_view SHARE_STATS = "/share/stats"; // [T1] GET

// ── Realtime (Ably SSE) ──
constexpr std::string_view REALTIME_DISCOVER = "/realtime/discover"; // [T1] GET
// HAR-11: the browser reads /realtime/discover then POSTs here for the Ably token,
// one capability per subscribed channel:
//   {"capabilities":[{"channel_pattern":"user:{user_id}","subscribe":true}]}
// Without this the SSE stream has no credential; discover alone is not enough.
constexpr std::string_view REALTIME_TOKEN = "/realtime/token"; // [T1] POST

// ── Studio API: Challenges / rewards ──
// HAR-11, daily-challenge state including the credit reward. Keys: current_level,
// challenges, total_credits, earned_credits, user_created_at, all_bonus,
// has_next_refresh, challenge_mode, reward_method, challenge_set. Read-only.
constexpr std::string_view CHALLENGE_PROGRESS = "/challenge/progress"; // [T1] GET

// ── Studio API: Reporting / refunds ──
// HAR-11: the copy the refund dialog shows before a report. {variant,
// refund_amount}. Read-only; this client files no reports.
constexpr std::string_view REPORT_V2_REFUND_PROMPT = "/report_v2/refund_prompt"; // [T1] GET

// ── Studio API: Listen for Credits (preferences) ──
// persona HAR. A human-labelling program that PAYS credits: rate clips for
// prompt-following, get paid per accepted task - the only family found so far that
// adds to the balance. Appears in /labs/configs as the `listen-and-rank` lab.
//   summary   {tasks_completed, credits_processed, credits_waiting, tasks_available,
//              daily_submit_limit_reached, daily_submit_cap:200,
//              next_available_in_seconds, rater_profile_required, …}
//   tasks     {task_id, review_items:[{key, url, …}], project, project_category}
//   submit    {task_id, preference:{<item_key>:<item_key>}, feedback,
//              listen_time_seconds:{<key>:<seconds>}} -> 403
//             `verification_required` until the rater profile + captcha are done
//   rewards   {current_streak_days, tasks_today, min_tasks_per_streak_day:5,
//              claimable[], next_reward{reward_key, credits, interval_days,
//              days_remaining}, …}
//   stats     {tasks_completed, credits_earned, listening_seconds, …}
//   profile   GET -> {} until filled; PUT the creator profile -> {profile:{…}}
//   leaderboard {window, metric, window_start, entries:[{rank, handle, …}]}
//   release-buffer  POST, empty body -> 200
// `submit` is captcha-gated in practice, so a GUI that pretends to submit without
// the owner's browser handoff would earn nothing.
constexpr std::string_view PREFERENCES_SUMMARY = "/preferences/summary"; // [T1] GET
constexpr std::string_view PREFERENCES_TASKS = "/preferences/tasks"; // [T1] GET
constexpr std::string_view PREFERENCES_SUBMIT = "/preferences/submit"; // [T1] POST
constexpr std::string_view PREFERENCES_TASKS_RELEASE_BUFFER = "/preferences/tasks/release-buffer"; // [T1] POST
constexpr std::string_view PREFERENCES_REWARDS = "/preferences/rewards"; // [T1] GET
constexpr std::string_view PREFERENCES_STATS = "/preferences/stats"; // [T1] GET
constexpr std::string_view PREFERENCES_PROFILE = "/preferences/profile"; // [T1] GET/PUT
constexpr std::string_view PREFERENCES_LEADERBOARD = "/preferences/leaderboard"; // [T1] GET
// Post-task survey, one slug per flow. Observed: "listen_and_rank".
constexpr std::string_view SURVEY_QUESTIONS = "/survey/survey-questions/{}"; // [T1] GET

// ── Studio API: Labs, integrations, chat, visuals ──
// persona HAR unless noted. Three are FEATURE-GATED for that account and answer 403
// `feature_disabled`; a 403 here is a gate, not a broken client.
//   labs/configs    -> [{lab_id, name_override, description_override,
//                       cover_image_url, staff_only, enabled_ga,
//                       has_statsig_segment}]; ids: live-radio, genre-wheel,
//                      listen-and-rank, milo
//   v2/integrations -> {connections:[]}, the in-app connector list, empty here
//   suno_chat/rooms POST {title} -> 403 "Suno Chat isn't available"
//   visual/models   -> 403 in this session (see the correction below)
//
// CORRECTION, app HAR 2026-11-26: `visual/models` answered 200 with the whole model
// matrix (see Visuals at the end of this file). So the 403 was an ACCOUNT gate, not a
// dead route, and the same holds for `suno_chat/rooms`. Do not read either 403 as
// "does not exist", nor the 200 as an entitlement for every account.
constexpr std::string_view LABS_CONFIGS = "/labs/configs"; // [T1] GET
constexpr std::string_view INTEGRATIONS_V2 = "/v2/integrations"; // [T1] GET
constexpr std::string_view SUNO_CHAT_ROOMS = "/suno_chat/rooms"; // [T1] POST, 403 gated
constexpr std::string_view VISUAL_MODELS = "/visual/models"; // [T1] GET, 403 gated / 200 body

// ── 2026-11-07 live UI capture [T1] ──
// Signed-in walk of /me, library tabs, trash, playlists, persona, create modes and
// the upload chain; bodies confirmed from the owner's DevTools HAR. The site's own
// bodies:
//   GET  /a/api/video/hooks/user_hooks?start_index=0&page_size=10&user_handle=<h>
//   GET  /a/api/video/hooks/me/liked/v2?start_index=0&page_size=10&user_handle=
//   GET  /a/api/video/hooks/suggested_clips?page_size=30&start_index=0
//   GET  /a/api/profiles/listen-history?limit=20
//   GET  /a/api/clips/trashed_v2?limit=20
//   GET  /a/api/playlist/me?page=1&show_trashed={false|true}&show_sharelist=false
//   GET  /a/api/project/me?page=1&sort=max_created_at_last_updated_clip&show_trashed=false&exclude_shared=false
//   GET  /a/api/lyrics-projects?limit=100&sort=updated_at
//   POST /a/api/unified/feed  {"feed_id":"library_albums"|"library_playlists",
//        "cursor":null,"page_size":12,"request_metadata":{"term":"",
//        "library_scope":"all"}[,"customization":{"include_synthetic":true}]}
//        -> {feed:{feed_id,feed_title,feed_direct_link,items[],presentation,item_count}}
//   POST /a/api/unified/homepage/explore  {"cursor":"3"}   cursor-paged
//   POST /a/api/gen/trash  {"trash":false,"clip_ids":[…]} -> {"ids":[…],
//        "is_trashed":false}   restore-to-library; trash:true is the twin
//   POST /a/api/playlist/v2/{id}/trash  {"undo":false}|{"undo":true} ->
//        {"success":true,"updated_fields":["is_trashed"],"errors":{}}
//        Both directions sent live; the playlist round-tripped back to active.
//   PUT  /a/api/persona/edit-persona/{id}/  {persona_id,name,description,
//        is_public,persona_type:"vox",user_input_styles,vox_audio_id,
//        vocal_start_s,vocal_end_s} -> 200
//   GET  /a/api/persona/get-persona-paginated/{id}/?page=1
//   POST /a/api/persona/{id}/toggle_love/  (fires on page load, no gesture)
//   POST /a/api/c/check  {"ctype":"generation"} -> {required:false,captcha_version:2}
//   POST /a/api/generate/v2-web/  one envelope for every create mode:
//        speech  -> metadata.is_speech=true, backing_music, mv:"chirp-goose"
//        sounds  -> task:"sound", mv:"chirp-hawk", metadata.sound_configs.user_loop
//        simple  -> task:"agentic_thinking" + gpt_description_prompt
//   Studio (multitrack):
//   GET  /a/api/studio/list-projects?limit=16&name=&archived=false&sort_order=desc
//   POST /a/api/studio/create-project?title=…&major_version=2   (query, no body)
//   GET  /a/api/studio/project/{id} -> {state:{tracks[],timing,…},latest_version_id,…}
//   GET  /a/api/agent/conversation/{project_id}?limit=100&include_internal=true
//   GET  /a/api/plugins/catalog?include_archived=true
//   GET  /a/api/plugins/{id}/presets
//   POST /a/api/prompts/suggestions/contextual  {signature:{has_audio_condition,
//        attached_song_count,source_genres[],image_count,has_video,has_lyrics},count}
//        -> {suggestions[],transform,is_genre_conditioned}
//   Image upload mirrors the audio chain:
//   POST /a/api/uploads/image/ {"extension":"png"} -> {id,url,fields,is_file_uploaded}
//   POST /a/api/uploads/image/{id}/upload-finish/ -> {upload_id,moderation_status}
//   GET  /a/api/statsig/experiment/forked-onboarding -> {onboarding_group,reason}
// Feature flags: the app never calls https://suno.com/api/feature-flags; the browser
// answers 401 there (gates are statsig). Authed shape remains unseen.
// Environment tiers: the bundle picks Datadog env by allowed base -
// `studio-api-prod` = prod, `studio-api-staging` = staging; the browser surface has
// moved to suno.com/a/api.
constexpr std::string_view VIDEO_HOOKS_USER_HOOKS = "/video/hooks/user_hooks"; // [T1] GET
constexpr std::string_view VIDEO_HOOKS_ME_LIKED = "/video/hooks/me/liked/v2"; // [T1] GET
constexpr std::string_view VIDEO_HOOKS_SUGGESTED_CLIPS = "/video/hooks/suggested_clips"; // [T1] GET
constexpr std::string_view PROFILES_LISTEN_HISTORY = "/profiles/listen-history"; // [T1] GET
constexpr std::string_view CLIPS_TRASHED_V2 = "/clips/trashed_v2"; // [T1] GET
constexpr std::string_view UNIFIED_HOMEPAGE_EXPLORE = "/unified/homepage/explore"; // [T1] POST
constexpr std::string_view PERSONA_EDIT = "/persona/edit-persona/{}/"; // [T1] PUT
constexpr std::string_view PERSONA_GET_PAGINATED = "/persona/get-persona-paginated/{}/"; // [T1] GET
constexpr std::string_view PERSONA_TOGGLE_LOVE = "/persona/{}/toggle_love/"; // [T1] POST
constexpr std::string_view GEN_TRASH = "/gen/trash"; // [T1] POST
constexpr std::string_view STUDIO_LIST_PROJECTS = "/studio/list-projects"; // [T1] GET
constexpr std::string_view STUDIO_CREATE_PROJECT = "/studio/create-project"; // [T1] POST (query)
constexpr std::string_view STUDIO_PROJECT_BY_ID = "/studio/project/{}"; // [T1] GET
constexpr std::string_view AGENT_CONVERSATION = "/agent/conversation/{}"; // [T1] GET
constexpr std::string_view PLUGINS_CATALOG = "/plugins/catalog"; // [T1] GET
constexpr std::string_view PLUGINS_PRESETS = "/plugins/{}/presets"; // [T1] GET
constexpr std::string_view UPLOADS_IMAGE = "/uploads/image/"; // [T1] POST
constexpr std::string_view UPLOADS_IMAGE_UPLOAD_FINISH = "/uploads/image/{}/upload-finish/"; // [T1] POST
constexpr std::string_view PROMPTS_SUGGESTIONS_CONTEXTUAL = "/prompts/suggestions/contextual"; // [T1] POST
constexpr std::string_view STATSIG_FORKED_ONBOARDING = "/statsig/experiment/forked-onboarding"; // [T1] GET

// ── 2026-11-26 mobile-app HAR [T1] ──
// The iOS app's own signed-in capture. Three facts bound how far it may be used:
//
//   1. HOST AND PREFIX. The app still uses `studio-api-prod.suno.com` under `/api`,
//      NOT suno.com/a/api, and most of its paths carry NO trailing slash
//      (`/billing/info`, `/playlist/create`, `/persona/get-personas`,
//      `/gen/{id}/aligned_lyrics/v2`). Both spellings answered 200 on their own
//      capture, so the constants above keep their slashes and no slash-less twin is
//      encoded here: deleting a slash is the "tidy it up" guess §2.2 forbids.
//   2. APP ATTEST. Every app generation submit is gated on Apple App Attest, not
//      only /c/check: a nonce route, then Suno-AppAttest-Platform/-Assertion/-Nonce/
//      -Key-Id on the submit. An assertion is hardware-backed, per-install and
//      registered against that app's bundle id, so a desktop client can neither
//      forge one nor obtain one. The app's route is not a way around the web gate.
//   3. VISUALS ARE ON for that account: visual/models answered 200 where the persona
//      HAR got 403. A gate opening on an account, not a route appearing.
//
// The app's bearer refresh is `POST /api/clerk/v1/client/sessions/{sid}/tokens` with
// `_is_native=true`, answering {jwt} plus Set-Cookie __session, sending no
// Authorization header (cookie-only). Clerk host-relative routes live in
// suno/auth/ClerkAuthClient.hpp, so it stays a comment: a third captured token
// variant, while `tokens`-first with `touch` fallback remains this client's order.

// App Attest handshake. POST (empty body) -> {"nonce": "<opaque>"}.
constexpr std::string_view DEVICE_ATTESTATION_NONCE = "/device_attestation/nonce"; // [T1] POST
// The app's submit route, NOT an alternative to GENERATE: the same batch envelope
// ({id, clips[], batch_size, status, created_at}) behind a different gate. The
// captured body names the generation keys: prompt, negative_tags,
// gpt_description_prompt, type:"gen", stream:true, make_instrumental,
// control_sliders, persona_id, vox_render_mode:"strict", task:"agentic_thinking",
// can_remix, show_remix, is_remix, priority, image_config. `metadata` reached the
// clip with keys this tree did not model: vox_render_mode, is_mumble, priority, task,
// control_sliders (audio_weight, style_weight, weirdness_constraint, aug_creativity)
// and image_config (use_image_config_template, id, default_cover_style).
// Deliberately wired nowhere: a desktop cannot produce an attestation.
constexpr std::string_view GENERATE_V2 = "/generate/v2"; // [T1] POST, App Attest

// Lyrics GENERATION, distinct from COWRITE_LYRICS (which edits user text).
// POST {"make_instrumental":false,"prompt":"[Verse 1]\n…"} -> {"id": "<lyrics id>"},
// then GET /generate/lyrics/{id} -> {text, title, status, error_message}.
// `status` was "running" on the only poll, so do not assume "complete" is the sole
// terminal state - `error_message` is the failure branch, empty while running.
constexpr std::string_view LYRICS_GENERATE = "/generate/lyrics"; // [T1] POST
constexpr std::string_view LYRICS_GENERATE_BY_ID = "/generate/lyrics/{}"; // [T1] GET, poll

// Autoplay/radio: seed a synthetic queue from one clip. POST
//   {"container_type":"synthetic_playlist", "override":false, "queue_id",
//    "device_id", "version_id", "context_id":"my_songs", "device_name",
//    "seed_item":{"content_type":"clip", "content_id":"<clip id>"}}
//   -> {"version_id", "state":{"context_container_type", "context_id",
//        "injected_items":[], "version_id"}}
// queue_id and version_id were CLIENT-minted UUIDs; the response's version_id was a
// DIFFERENT UUID, so the server's queue version is its own - do not assume the
// client's was accepted. `injected_items[]` was empty at start: it is the injected
// set, not the queue content, and the seed lives in `seed_item`. Only
// `override:false` is captured; what `true` replaces is unproven.
constexpr std::string_view QUEUE_START = "/queue/start"; // [T1] POST

// The one captured read that states what a clip IS rather than what it came from.
// GET /clips/clip_roots?clip_id=<id> -> {"clips": [<song_schema>],
// "clip_attribution_type": "original"}. An EMPTY clips[] with "original" is a real
// observed answer (an original song), not a failed read - the same discipline
// parseAttribution keeps for source_clips[]. Companion of CLIP_ATTRIBUTION:
// attribution answers "derived from what", this answers "is it a root at all".
//
// CAVEAT, which is why the caller degrades instead of retrying: the call was captured
// on studio-api-prod and this constant joins API_BASE (suno.com/a/api), a live alias
// only for the routes probed on both. So the path is [T1] but its spelling on /a/api
// is unverified: a 404 there is a base variant, and SunoClipDetailService settles the
// section empty on any non-2xx.
constexpr std::string_view CLIP_ROOTS = "/clips/clip_roots"; // [T1] GET

// Per-playlist sync token. POST {"playlists":{"<playlist id>":"<token>"}} ->
//   {"playlists":[{"playlist_id": "<id>", "sync_token": "<base64>"}]}
// The observed answer echoed THE SAME TOKEN the request sent, so this shows a round
// trip and nothing about minting, advancing or invalidating a token, and what the
// route is FOR is uncaptured. Store and echo only.
constexpr std::string_view PLAYLIST_SYNC_V2 = "/playlist/sync/v2"; // [T1] POST

// ── Studio API: Visuals (image/video generation) [T1] ──
// app HAR. VISUAL_MODELS above answered 200 here; its body is the matrix this family
// selects from:
//   {models:[{id, label, tier, mediaType, provider, description, resolutions,
//             aspects, durations, chainedDurations, defaultTakes, maxTakes,
//             maxPromptChars, maxReferenceImages, referenceMode, tasks[], plans[],
//             staffOnly, credits:{...}}]}
// Fast tier: video-1 (480p, perSecond.480p 15) and image-1 (perGeneration 1,
// maxPromptChars 800). Standard: video-2 (720p, perSecond.720p 30), image-2 (25).
// Max: image-4 (50). Video durations 5-15 s with chainedDurations [30,60], tasks
// text_to_video/image_to_video/extend, referenceMode `first_last`; image tasks are
// text_to_image/image_edit, referenceMode `references`. Credits are per-model server
// data - never derive a cost from a tier name.

// One request yields TWO takes by default (`takeCount: 2`), each with its own
// creationId and status. POST
//   {"prompt", "model":"image-1", "idempotencyKey", "aspect":"9:16",
//    "task":"text_to_image"}
//   -> {aspect, id:"gen_…", mediaType, model, origin:"visual", prompt, requestId,
//       rev, runId, status:"queued", takeCount, takes:[{creationId, take, status}],
//       credits:{charged, refunded, reserved}, eta:{expectedMs, …}, task}
// Poll GET /visual/generations/{id} -> the same envelope with status "running" and
// takes[].providerPhase "queued". `credits.reserved` is held while queued, so a
// queued generation is not free and the same idempotencyKey must not be reused.
constexpr std::string_view VISUAL_GENERATIONS = "/visual/generations"; // [T1] POST
constexpr std::string_view VISUAL_GENERATION_BY_ID = "/visual/generations/{}"; // [T1] GET, poll

// Reference-image upload, mirroring the audio and image chains:
//   POST {"bytes", "contentType":"image/jpeg"} -> 201. The body is NOT reproduced, so
//        its key set is uncaptured; only the id the follow-up uses was observed.
//   POST /{id}/complete (empty body) -> {contentType, createdAt, id, liked,
//        mediaType, ownerUserId, rev, s3Key, source:"uploaded", status:"pending"}
// `status` is "pending" on complete: moderation is a later state, and nothing says
// when it settles.
constexpr std::string_view VISUAL_ASSETS_UPLOADS = "/visual/assets/uploads"; // [T1] POST
constexpr std::string_view VISUAL_ASSETS_UPLOAD_COMPLETE =
        "/visual/assets/uploads/{}/complete"; // [T1] POST

// Suno's own visualizer backgrounds:
//   {backgrounds:[{group:"visualizer", id, label, ref:"preset:visualizer-1a",
//                  imageUrl, width, height}]}
// Read-only and free. Recorded, NOT consumed: this client renders through projectM v4
// and `ref` is a Suno asset id with no projectM file behind it.
constexpr std::string_view VISUAL_PRESETS = "/visual/presets"; // [T1] GET

// The BATCHED cover-art generator's poll, distinct from VIDEO_GEN_POLL_BATCHES.
// POST /video_gen/image/generate -> {batch_id, status:"processing", title,
// image_ids[]}: ids arrive before URLs. GET /video_gen/image/generate/{batch id} ->
//   {batch_id, prompt_text, status, images:[{id, image_url, status, display_order}]}
// image_ids is the id space playlist/v2/{id}/cover-image wants; the URL is what a UI
// shows. Poll this route, never construct the URL.
constexpr std::string_view VIDEO_GEN_IMAGE_POLL = "/video_gen/image/generate/{}"; // [T1] GET

// App chrome, not a contract: {language:"en", platform:"ios"} for this build.
constexpr std::string_view CMS_INFO_CHIP = "/cms/create/info-chip"; // [T1] GET

// The personas this account LOVES: same persona objects as PERSONA_LIST (each
// wrapping its `clip`, plus root_clip_id), returned as {personas:[…]}.
constexpr std::string_view PERSONA_GET_LOVED = "/persona/get-loved-personas"; // [T1] GET

// ── Legacy base (NOT under API_BASE) ──
// GET https://suno.com/api/feature-flags answered 401 anonymously in the 2026-10-24
// capture. Absolute on purpose: the /api prefix is part of the captured path, and no
// /a/api/feature-flags request exists, so joining this to API_BASE would invent a route.
constexpr std::string_view FEATURE_FLAGS_LEGACY_URL = "https://suno.com/api/feature-flags"; // [T1] 401 anon

// ── B-Side / Orchestrator ──
// Recon/research only; joined to MODAL_BASE, not API_BASE.
constexpr std::string_view ORCHESTRATOR_CHAT = "/v1/orchestrator/chat"; // [LEAD]
constexpr std::string_view ORCHESTRATOR_HISTORY = "/v1/orchestrator/history"; // [LEAD]

// ── CDN ──
// HAR-11: the m4a progressive body is served from CDN_CLOUDFRONT_BASE + this path
// (four clips answered 200). The mp3 spelling is still a constructed fallback.
constexpr std::string_view CDN_CLIP_MP3 = "/{}.mp3"; // [LEAD]
constexpr std::string_view CDN_CLIP_M4A = "/1/clip/{}.m4a"; // [T1]

} // namespace vc::suno::endpoints
