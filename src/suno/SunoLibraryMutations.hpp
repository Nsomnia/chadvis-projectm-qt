#pragma once
// SunoLibraryMutations.hpp — the ONE owner of every write this client makes
// against a user's own Suno library and playlists.
//
// Evidence: docs/suno_api/ENDPOINT-INVENTORY.md §5.9 (request contracts) and §1.5
// (flat bodies). The REQUEST side is [T1]: 2026-09-30 recon let the server's own
// validator name every required field, its type and each enum's full member list.
// The RESPONSE side was never captured — every observed reply below is a
// rejection — so a 2xx settles `MutationOutcome::Accepted` and NOTHING is parsed.
// §5.13 later captured success bodies for the reaction and playlist verbs and
// changed nothing: `playlist/trash` succeeds with 204 and no body, and
// `update_reaction_type` OMITS `reaction_type` when a reaction is cleared
// (never ""). A parser written against either fails on the success path.
//
// Exactly one key is read, and only on failure: a string `detail` (§1.5 — the
// `loc` chain beside it is a renamed projection, not a wire format, so no
// RFC 9457 parser exists here). `is_public: true` means "we asked for public",
// not "the clip is public": the result carries no new state and the UI re-reads
// the library rather than trust a write it did not observe.
//
// No like/unlike path: a like is a reaction write (GEN_UPDATE_REACTION_TYPE,
// HAR-11 [T1]), not a verb — inventing `/clips/{}/toggle_like` is the failure
// AGENTS.md §1 names. Trash is `gen/trash` + `playlist/v2/{id}/trash` (UI-07
// [T1]); `clips/delete/` answered 404 and no DELETE was ever probed.
//
// Fail closed in two independent layers, both required: `isEnabled()` — a
// C++-only master switch, false on construction, with NO Q_INVOKABLE setter, so a
// runtime toggle can never ship an unwired surface — and the owning surface's
// gate verdict via an injected `GateResolver` (null fails closed, so constructing
// this before the account manager exists is safe rather than permissive). Either
// refusal is `MutationOutcome::Refused`, emitted on the normal per-subject
// channel so a UI learns why instead of showing a dead button.
//
// Every request goes through `SunoClient::enqueueAuthenticatedRequest`, the only
// authenticated `/api/*` path: it owns the credential, request epoch, bounded body
// reader and host allowlist, and accepts GET/POST only — which matches every
// captured verb. A second HTTP path here would bypass all four protections.
//
// No local state is written: `SunoDatabase` has no write API for
// `is_liked`/`is_trashed`/`is_public`, and writing the requested value would
// assert a state the server never confirmed.

#include <QJsonArray>
#include <QJsonObject>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>
#include <string_view>

class QNetworkReply;

namespace vc::suno {

class GateResolver;
class SunoClient;

/// A verb whose request contract is `[T1]`. Closed set; a verb with no owning
/// gate can never reach `Available` and is never sent.
enum class MutationVerb {
    SetVisibility,           ///< POST /api/gen/{gen_id}/set_visibility/
    ToggleRemixPermission,   ///< POST /api/clips/{clip_id}/toggle_remixes/
    ToggleShowRemixes,       ///< POST /api/clips/{clip_id}/toggle_show_remixes
    UpdateFeedbackState,     ///< POST /api/gen/{gen_id}/update_feedback_state/
    ShareLink,               ///< POST /api/share/link
    PlaylistSetMetadata,     ///< POST /api/playlist/set_metadata
    PlaylistUpdateClips,     ///< POST /api/playlist/update_clips/
    PlaylistTracksAdd,       ///< POST /api/playlist/v2/{id}/tracks/add
    PlaylistTracksRemove,    ///< POST /api/playlist/v2/{id}/tracks/remove
    PlaylistTracksReorder,   ///< POST /api/playlist/v2/{id}/tracks/reorder-by-index
    PlaylistCoverImage,      ///< POST /api/playlist/v2/{id}/cover-image
    ClipTrashRestore,        ///< POST /api/gen/trash — UI-07 [T1] (see GEN_TRASH)
    PlaylistTrashV2,         ///< POST /api/playlist/v2/{id}/trash — UI-07 [T1]
    UpdateReactionType,      ///< POST /api/gen/{gen_id}/update_reaction_type/ — §5.13 [T1]
    PlaylistCreate,          ///< POST /api/playlist/create/ — §5.13 [T1]
    PlaylistTrash,           ///< POST /api/playlist/trash/ — §5.13 [T1], 204
};

/// `const char*`: Qt's QCOMPARE finds the overload by ADL and needs this type.
[[nodiscard]] constexpr const char* toString(const MutationVerb verb) noexcept
{
    switch (verb) {
        case MutationVerb::SetVisibility:
            return "set-visibility";
        case MutationVerb::ToggleRemixPermission:
            return "toggle-remix-permission";
        case MutationVerb::ToggleShowRemixes:
            return "toggle-show-remixes";
        case MutationVerb::UpdateFeedbackState:
            return "update-feedback-state";
        case MutationVerb::ShareLink:
            return "share-link";
        case MutationVerb::PlaylistSetMetadata:
            return "playlist-set-metadata";
        case MutationVerb::PlaylistUpdateClips:
            return "playlist-update-clips";
        case MutationVerb::PlaylistTracksAdd:
            return "playlist-tracks-add";
        case MutationVerb::PlaylistTracksRemove:
            return "playlist-tracks-remove";
        case MutationVerb::PlaylistTracksReorder:
            return "playlist-tracks-reorder";
        case MutationVerb::PlaylistCoverImage:
            return "playlist-cover-image";
        case MutationVerb::ClipTrashRestore:
            return "clip-trash-restore";
        case MutationVerb::PlaylistTrashV2:
            return "playlist-trash-v2";
        case MutationVerb::UpdateReactionType:
            return "update-reaction-type";
        case MutationVerb::PlaylistCreate:
            return "playlist-create";
        case MutationVerb::PlaylistTrash:
            return "playlist-trash";
    }
    return "unknown";
}

/// Four values because "it did not work" is not one thing: acting on the wrong
/// one either retries a permanent refusal or reports a blip as a server decision.
enum class MutationOutcome {
    /// 2xx. The body was not parsed and no field of it is asserted.
    Accepted,
    /// Nothing was sent: switch off, gate refused, or malformed arguments.
    /// `reason` is this client's own sentence and always populated.
    Refused,
    /// The server answered non-2xx. `reason` is its string `detail` when
    /// observed, otherwise a status-only sentence.
    Rejected,
    /// Sent, no verdict readable: transport error or an over-cap body that
    /// `SunoClient` aborted. Distinct from `Rejected` because retry may work.
    Failed,
};

[[nodiscard]] constexpr const char* toString(const MutationOutcome outcome) noexcept
{
    switch (outcome) {
        case MutationOutcome::Accepted:
            return "accepted";
        case MutationOutcome::Refused:
            return "refused";
        case MutationOutcome::Rejected:
            return "rejected";
        case MutationOutcome::Failed:
            return "failed";
    }
    return "unknown";
}

/// One settled mutation. `httpStatus` is 0 for `Refused`/`Failed`.
/// Deliberately no field carries a new subject value — no `isPublic`, no
/// `clipIds`, no share URL: inventing one would present a fake link as real.
struct MutationResult {
    MutationVerb verb{MutationVerb::SetVisibility};
    /// Clip, gen or playlist id. Never empty once anything was sent.
    QString subjectId;
    MutationOutcome outcome{MutationOutcome::Refused};
    int httpStatus{0};
    /// Empty only for a clean `Accepted`.
    QString reason;
};

/// The one enum in §5.9 whose complete member list was captured, so the only one
/// validated against. `cover_source.type` is always `generated` (§5.15) and is
/// spelled inline in the body builder instead of getting a one-value enum.
enum class PlaylistUpdateType {
    Add,
    Remove,
    RemoveById,
    Reorder,
};

[[nodiscard]] constexpr const char* toString(const PlaylistUpdateType type) noexcept
{
    switch (type) {
        case PlaylistUpdateType::Add:
            return "add";
        case PlaylistUpdateType::Remove:
            return "remove";
        case PlaylistUpdateType::RemoveById:
            return "remove_by_id";
        case PlaylistUpdateType::Reorder:
            return "reorder";
    }
    return "unknown";
}

/// `request.reaction` on `update_reaction_type` (§5.13): two members plus `null`,
/// where `null` is the clear rather than a member — hence
/// `std::optional<ReactionType>` instead of a `None` enumerator.
enum class ReactionType {
    Like,    ///< `"LIKE"` -> reply carries `reaction_type:"L"`
    Dislike, ///< `"DISLIKE"` -> reply carries `reaction_type:"D"`
};

[[nodiscard]] constexpr const char* toString(const ReactionType type) noexcept
{
    switch (type) {
        case ReactionType::Like:
            return "LIKE";
        case ReactionType::Dislike:
            return "DISLIKE";
    }
    return "unknown";
}

/// `set_metadata` request (§5.13, HAR-11):
/// `{title, image_url, is_audio_upload_tos_accepted}`.
/// The TOS flag is typed rather than a loose object key: uploaded audio is a
/// different publication contract, and `false` means "the user has not
/// accepted", never "we did not ask".
struct ClipMetadataUpdate {
    QString title;
    QString imageUrl;
    bool isAudioUploadTosAccepted{false};
};

/// `set_audio_description` request (§5.14, HAR-11):
/// `{gemini_description_accepted, audio_content_types}`. A consent record, so
/// both are typed fields.
struct AudioDescriptionConsent {
    bool geminiDescriptionAccepted{false};
    /// Captured values: "Song Demo", "Voice", "Sample" — NOT a complete member
    /// list (§5.14), so unfamiliar values pass through rather than being refused.
    QStringList audioContentTypes;
};

/// The transport for every `[T1]` library/playlist mutation.
/// Single-threaded, like every service in `src/suno/`: constructed on the GUI
/// thread, replies arrive there. Borrowed `SunoClient*` must outlive it; borrowed
/// `GateResolver*` may be null, and null refuses.
class SunoLibraryMutations final : public QObject {
    Q_OBJECT

public:
    /// §5.9, from the server's own validator: `clip_ids` holds 1–100 items.
    /// Enforced here so an oversized batch is one clear refusal, not a 422 whose
    /// `detail` is an opaque Python repr.
    static constexpr int kMinPlaylistClipIds = 1;
    static constexpr int kMaxPlaylistClipIds = 100;

    explicit SunoLibraryMutations(SunoClient* client, QObject* parent = nullptr);

    /// Borrowed and nullable: null refuses every verb, which is the safe answer
    /// between construction and the account manager existing. Re-set on account
    /// replacement.
    void setGateResolver(const GateResolver* gates) noexcept;

    [[nodiscard]] bool isEnabled() const noexcept { return enabled_; }

    /// The C++-only master switch. Off on construction.
    /// Returns false and changes nothing if `enabled` is true while the owning
    /// gate is not `Available`, so the switch never claims more than the evidence
    /// floor permits. `[[nodiscard]]` because a refused enable looks exactly like
    /// an accepted one. Deliberately not `Q_INVOKABLE`: a runtime toggle is the
    /// hazard AGENTS.md §1 exists to prevent.
    [[nodiscard]] bool setEnabled(bool enabled);

    /// Enabled **and** the gate permits. The single question a UI asks.
    [[nodiscard]] bool isAvailable() const;

    /// Why `isAvailable()` is false, naming which layer refused; empty when
    /// available. The gate is named before the switch, mirroring
    /// `GateResolver`'s resolution order and giving the actionable sentence.
    [[nodiscard]] QString unavailableReason() const;

    /// True while a mutation waits for its reply. Not a throttle — `SunoClient`
    /// owns the queue and rate limiting — just "is that button still working?"
    [[nodiscard]] bool isBusy() const noexcept { return inFlight_ > 0; }

    /// Replies still outstanding. Diagnostics only; a UI wants `isBusy()`.
    [[nodiscard]] int inFlight() const noexcept { return inFlight_; }

    // ── The verbs ──
    // Each returns whether the request was ENQUEUED; false means it settled
    // `Refused` with the reason already on `mutationSettled`, so ignoring the
    // bool cannot strand a UI. No bool parameter defaults: a verb takes the
    // target state explicitly, because a mutation reply cannot be read back and
    // toggle-by-guess silently inverts a user's visibility.

    /// POST /api/gen/{gen_id}/set_visibility/ — body `is_public: boolean`.
    [[nodiscard]] bool setClipVisibility(const QString& genId, bool isPublic);

    /// POST /api/clips/{clip_id}/toggle_remixes/ — body `can_remix: boolean`.
    [[nodiscard]] bool setClipRemixPermission(const QString& clipId, bool canRemix);

    /// POST /api/clips/{clip_id}/toggle_show_remixes — body `show_remix: boolean`.
    [[nodiscard]] bool setClipShowRemixes(const QString& clipId, bool showRemix);

    /// POST /api/gen/{gen_id}/update_feedback_state/ — body
    /// `feedback_reason: string`. Only the type was captured, so the value is
    /// passed through verbatim and never checked against a guessed member list.
    [[nodiscard]] bool setClipFeedbackState(const QString& genId,
                                            const QString& feedbackReason);

    /// POST /api/share/link — body `content_id: string`, `content_type: string`.
    /// Both are bare strings in the capture and `content_type` values were not
    /// observed, so it is unconstrained; only an empty identifier is refused.
    /// Nothing reads a link out of the response: no response was captured.
    [[nodiscard]] bool requestShareLink(const QString& contentId,
                                        const QString& contentType);

    /// POST /api/playlist/set_metadata — body `name`, `description`,
    /// `playlist_id`, all strings.
    [[nodiscard]] bool setPlaylistMetadata(const QString& playlistId,
                                           const QString& name,
                                           const QString& description);

    /// POST /api/playlist/update_clips/ — body `playlist_id: string`,
    /// `update_type` (one of four, validated), `metadata: object`.
    /// The contents of `metadata` were not captured, only its type, so it is
    /// forwarded verbatim and no key is invented or interpreted.
    [[nodiscard]] bool updatePlaylistClips(const QString& playlistId,
                                           PlaylistUpdateType updateType,
                                           const QJsonObject& metadata);

    /// POST /api/playlist/v2/{id}/tracks/add — body `clip_ids`, 1–100.
    [[nodiscard]] bool addClipsToPlaylist(const QString& playlistId,
                                          const QStringList& clipIds);

    /// POST /api/playlist/v2/{id}/tracks/remove — body `clip_ids`, 1–100.
    [[nodiscard]] bool removeClipsFromPlaylist(const QString& playlistId,
                                               const QStringList& clipIds);

    /// POST /api/playlist/v2/{id}/tracks/reorder-by-index — body `positions`.
    /// Captured as an array with nothing known about its elements, so they are
    /// forwarded as given: inventing an element schema is inventing a response.
    [[nodiscard]] bool reorderPlaylistTracks(const QString& playlistId,
                                             const QJsonArray& positions);

    /// POST /api/gen/trash — body `trash: boolean`, `clip_ids: array`.
    /// UI-07 [T1]: `{"trash":false,"clip_ids":[…]}` -> `{"ids":[…],
    /// "is_trashed":false}`; `trash:true` is the twin direction. Only
    /// non-emptiness is enforced — the 1–100 bound belongs to the playlist
    /// tracks routes, not this one.
    [[nodiscard]] bool setClipsTrashed(const QStringList& clipIds, bool trashed);

    /// POST /api/playlist/v2/{id}/trash — body `undo: boolean`.
    /// UI-07 [T1]: both directions -> `{"success":true,
    /// "updated_fields":["is_trashed"],"errors":{}}`. Prefer over legacy
    /// `playlist/trash/` (204, no outcome). Takes the trashed state; `undo` is
    /// derived as `!trashed`.
    [[nodiscard]] bool setPlaylistTrashed(const QString& playlistId, bool trashed);

    /// POST /api/playlist/v2/{id}/cover-image — body
    /// `{"cover_source": {"id": <image_s3_id>, "type": "generated"}}` (§5.15).
    /// The id is the `image_<uuid>` that `SunoCoverArtService` produces; a clip
    /// id earns 404 `cover_source_not_found`.
    [[nodiscard]] bool setPlaylistCoverImage(const QString& playlistId,
                                             const QString& imageId);

    /// POST /api/gen/{gen_id}/update_reaction_type/ — body `reaction`,
    /// `recommendation_metadata: object`.
    /// §5.13: `reaction_type` in the reply is the request value's initial and is
    /// absent — never "" — when `null` was sent, so a cleared reaction is "the
    /// key is missing". Nothing here parses it.
    [[nodiscard]] bool setReaction(const QString& genId,
                                   std::optional<ReactionType> reaction);

    /// POST /api/playlist/create/ — body `name`, `description`.
    /// §5.13: the reply is the full 25-key playlist, left unparsed; a caller that
    /// wants the new object re-reads `/playlist/me`.
    [[nodiscard]] bool createPlaylist(const QString& name,
                                      const QString& description);

    /// POST /api/playlist/trash/ — body `playlist_id`, FLAT.
    /// §5.13: success is 204 with no body. The nested `{"spec":{…}}` variant
    /// answers 422 while naming `spec.playlist_id`: the route accepts more than
    /// one schema and the error reports the wrong one. `setPlaylistTrashed` (v2)
    /// is better — it reports a per-field outcome, this route reports nothing.
    [[nodiscard]] bool trashPlaylist(const QString& playlistId);

    // ── Body and endpoint builders ──
    // Public and static so the request side is testable without a network. Flat
    // by construction (§1.5: a nested body fails validation where the flat one
    // reaches the handler, and the reported `loc` chain is a renamed projection
    // that must never be walked to build a payload). Only
    // `playlistCoverImageBody` nests, under `cover_source` per §5.15.

    [[nodiscard]] static QJsonObject visibilityBody(bool isPublic);
    [[nodiscard]] static QJsonObject remixPermissionBody(bool canRemix);
    [[nodiscard]] static QJsonObject showRemixesBody(bool showRemix);
    [[nodiscard]] static QJsonObject feedbackStateBody(const QString& feedbackReason);
    [[nodiscard]] static QJsonObject shareLinkBody(const QString& contentId,
                                                  const QString& contentType);
    [[nodiscard]] static QJsonObject playlistMetadataBody(const QString& playlistId,
                                                          const QString& name,
                                                          const QString& description);
    [[nodiscard]] static QJsonObject playlistUpdateClipsBody(
            const QString& playlistId, PlaylistUpdateType updateType,
            const QJsonObject& metadata);
    [[nodiscard]] static QJsonObject playlistClipIdsBody(const QStringList& clipIds);
    [[nodiscard]] static QJsonObject playlistReorderBody(const QJsonArray& positions);
    [[nodiscard]] static QJsonObject playlistCoverImageBody(const QString& imageId);
    [[nodiscard]] static QJsonObject clipTrashBody(const QStringList& clipIds, bool trash);
    [[nodiscard]] static QJsonObject playlistTrashBody(bool undo);
    [[nodiscard]] static QJsonObject reactionBody(std::optional<ReactionType> reaction);
    [[nodiscard]] static QJsonObject playlistCreateBody(const QString& name,
                                                        const QString& description);
    [[nodiscard]] static QJsonObject legacyPlaylistTrashBody(const QString& playlistId);
    [[nodiscard]] static QJsonObject metadataBody(const ClipMetadataUpdate& metadata);
    [[nodiscard]] static QJsonObject audioDescriptionBody(
            const AudioDescriptionConsent& consent);

    /// The status-only verdict `handleReply` settles on, extracted so the §5.13
    /// rule is testable without a network: a 204 with no body is a success.
    [[nodiscard]] static MutationOutcome outcomeForStatus(int httpStatus) noexcept;

    /// Path template with `{id}` filled from `id`, percent-encoded: captured ids
    /// are UUIDs where encoding is the identity, but an id from a feed body is
    /// server-controlled text, and an unencoded `/` or `..` would reshape the
    /// route rather than select a clip.
    [[nodiscard]] static QString endpointFor(MutationVerb verb, const QString& id);

    /// The owning `FeatureGate` for a verb, for the resolver query. Implemented
    /// in the .cpp because it needs `FeatureFlags.hpp`.
    [[nodiscard]] static const char* surfaceTitleFor(MutationVerb verb) noexcept;

signals:
    /// One mutation reached a terminal state, carrying its subject id. Per
    /// subject rather than an aggregate string, so one silent failure in a batch
    /// does not leave every card stuck on "Saving".
    void mutationSettled(const vc::suno::MutationResult& result);

    /// `isAvailable()`/`unavailableReason()` may have changed — the resolver's
    /// verdict moved when the server flag map arrived, or the switch changed.
    void availabilityChanged();

private:
    /// The single send path, which makes "no second HTTP path" structural.
    [[nodiscard]] bool dispatch(MutationVerb verb, const QString& subjectId,
                                const QString& endpoint, const QJsonObject& body);

    void handleReply(QNetworkReply* reply, MutationVerb verb, const QString& subjectId);

    /// The one and only emit path, so a result can never be reported twice or
    /// not at all.
    void settle(MutationVerb verb, const QString& subjectId, MutationOutcome outcome,
                int httpStatus, const QString& reason);

    /// The gate query: false with a populated `reasonOut` when the owning
    /// surface is not `Available`, including when `gates_` is null. A bool rather
    /// than `GateVerdict` so this header does not pull `FeatureFlags.hpp` into a
    /// QML bridge.
    [[nodiscard]] bool gatePermits(MutationVerb verb, QString& reasonOut) const;

    /// One representative verb per writable surface, all permitted. Used by BOTH
    /// `setEnabled` and `isAvailable`: two predicates would let the switch report
    /// success while `isAvailable()` disagreed, showing enabled buttons over
    /// verbs that refuse.
    [[nodiscard]] bool everyGatePermits(QString* reasonOut) const;

    /// Shared path for the two `clip_ids` verbs, which differ only in route.
    /// Enforces the 1–100 bound once so the call sites cannot drift.
    /// `verbPhrase` completes the refusal sentence ("could not be added to").
    [[nodiscard]] bool playlistClipIdsMutation(MutationVerb verb, std::string_view tmpl,
                                               const QString& playlistId,
                                               const QStringList& clipIds,
                                               const QString& verbPhrase);

    /// Refuse locally, report `reason`, return false so a verb can `return
    /// refuse(...)`.
    [[nodiscard]] bool refuse(MutationVerb verb, const QString& subjectId,
                              const QString& reason);

    SunoClient* client_{nullptr};
    const GateResolver* gates_{nullptr};
    bool enabled_{false};
    /// Replies still outstanding. Not a queue limit — `SunoClient` owns that.
    int inFlight_{0};
};

} // namespace vc::suno

Q_DECLARE_METATYPE(vc::suno::MutationResult)