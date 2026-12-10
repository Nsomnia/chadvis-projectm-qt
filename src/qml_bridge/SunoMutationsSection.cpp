#include "SunoMutationsSection.hpp"

#include <QJsonArray>
#include <QTimer>
#include <QJsonObject>
#include <QJsonValue>

#include <optional>

#include "core/Logger.hpp"
#include "suno/SunoAccountManager.hpp"
#include "suno/SunoLibraryMutations.hpp"
#include "ui/controllers/SunoController.hpp"

namespace qml_bridge {

namespace {

using vc::suno::MutationOutcome;
using vc::suno::MutationVerb;
using vc::suno::PlaylistUpdateType;

/// True for the seven clip-scoped verbs; the rest act on a playlist.
/// This routing is what keeps the two settled signals honest: a playlist id must
/// never arrive on the signal a clip card listens to.
[[nodiscard]] bool isClipScoped(const MutationVerb verb) noexcept {
    switch (verb) {
        case MutationVerb::SetVisibility:
        case MutationVerb::ToggleRemixPermission:
        case MutationVerb::ToggleShowRemixes:
        case MutationVerb::UpdateFeedbackState:
        case MutationVerb::ShareLink:
        case MutationVerb::ClipTrashRestore:
        case MutationVerb::UpdateReactionType:
            return true;
        case MutationVerb::PlaylistSetMetadata:
        case MutationVerb::PlaylistUpdateClips:
        case MutationVerb::PlaylistTracksAdd:
        case MutationVerb::PlaylistTracksRemove:
        case MutationVerb::PlaylistTracksReorder:
        case MutationVerb::PlaylistCoverImage:
        case MutationVerb::PlaylistTrashV2:
        case MutationVerb::PlaylistCreate:
        case MutationVerb::PlaylistTrash:
            return false;
    }
    return false;
}

/// `update_type` arrives as a string; the four members are captured, so the map is
/// evidence-backed. An unrecognised string returns nullopt rather than defaulting,
/// because a silent `add` is the worst available outcome.
[[nodiscard]] std::optional<PlaylistUpdateType> playlistUpdateTypeFrom(const QString& text) {
    if (text == QLatin1String("add")) {
        return PlaylistUpdateType::Add;
    }
    if (text == QLatin1String("remove")) {
        return PlaylistUpdateType::Remove;
    }
    if (text == QLatin1String("remove_by_id")) {
        return PlaylistUpdateType::RemoveById;
    }
    if (text == QLatin1String("reorder")) {
        return PlaylistUpdateType::Reorder;
    }
    return std::nullopt;
}

} // namespace

SunoMutationsSection::SunoMutationsSection(QObject* parent) : QObject(parent) {}

SunoMutationsSection::~SunoMutationsSection() {
    destroyService();
}

void SunoMutationsSection::attach(vc::suno::SunoController* controller,
                                   vc::suno::SunoClient* client) {
    controller_ = controller;
    client_ = client;
    ensureServiceForController();
}

void SunoMutationsSection::detach() {
    destroyService();
    controller_ = nullptr;
    client_ = nullptr;
}

void SunoMutationsSection::attemptEnable() {
    if (!service_ || service_->isAvailable()) {
        return;
    }
    if (!service_->setEnabled(true)) {
        LOG_DEBUG("SunoMutationsSection: mutation surface stays off: {}",
                  service_->unavailableReason().toStdString());
        return;
    }
    LOG_INFO("SunoMutationsSection: mutation surface enabled");
}

void SunoMutationsSection::onGatesChanged() {
    // Gates are enabled after the services are built, so the attempt at
    // construction is refused on a cold start and this retry is what lands. A
    // refusal here is the honest state; log once per attempt, with the reason.
    attemptEnable();
    emit availabilityChanged();
}

bool SunoMutationsSection::available() const {
    return service_ && service_->isAvailable();
}

QString SunoMutationsSection::unavailableReason() const {
    if (!service_) {
        return QStringLiteral("Library changes need a signed-in Suno account.");
    }
    return service_->unavailableReason();
}

bool SunoMutationsSection::busy() const { return service_ && service_->isBusy(); }

vc::suno::SunoLibraryMutations* SunoMutationsSection::ensureService() {
    if (service_ && client_) {
        return service_;
    }
    ensureServiceForController();
    return service_;
}

void SunoMutationsSection::ensureServiceForController() {
    if (service_) {
        // Re-point, do not construct: the resolver lives in SunoAccountManager,
        // which is replaced on every sign-in, so a construction-time pointer dangles.
        if (controller_ && controller_->accountManager()) {
            service_->setGateResolver(&controller_->accountManager()->gates());
        }

        return;
    }
    if (!client_) {
        return;
    }
    service_ = new vc::suno::SunoLibraryMutations(client_, this);
    // Borrowed and following the account (the resolver moves on sign-in). A null
    // one — no account manager yet — fails closed inside the service.
    if (controller_ && controller_->accountManager()) {
        service_->setGateResolver(&controller_->accountManager()->gates());
    }
    // Enabled once, here only: T0011 held it off until the wire format was proven
    // (§5.13 captures, owner grant 2026-10-30). The resolver still decides, and a
    // refusal is logged rather than swallowed.
    // Same entry point as the signal on purpose: this also runs when the service is
    // re-created after a sign-out, when `gatesChanged` has already passed — without
    // it the surface stays off until the next refresh.
    attemptEnable();
    connect(service_, &vc::suno::SunoLibraryMutations::availabilityChanged, this,
            &SunoMutationsSection::availabilityChanged);
    connect(service_, &vc::suno::SunoLibraryMutations::mutationSettled, this,
            [this](const vc::suno::MutationResult& result) {
                settle(static_cast<int>(result.verb), result.subjectId,
                       static_cast<int>(result.outcome), result.reason);
            });
}

void SunoMutationsSection::destroyService() {
    if (service_) {
        disconnect(service_, nullptr, this, nullptr);
        delete service_;
        service_ = nullptr;
        emit busyChanged();
        emit availabilityChanged();
    }
}

void SunoMutationsSection::settle(const int verb, const QString& subjectId, const int outcome,
                                  const QString& reason) {
    const auto verbEnum = static_cast<MutationVerb>(verb);
    const auto outcomeEnum = static_cast<MutationOutcome>(outcome);
    const QString verbName = QString::fromLatin1(vc::suno::toString(verbEnum));
    const QString outcomeName = QString::fromLatin1(vc::suno::toString(outcomeEnum));

    if (isClipScoped(verbEnum)) {
        emit clipSettled(subjectId, verbName, outcomeName, reason);
    } else {
        emit playlistSettled(subjectId, verbName, outcomeName, reason);
    }

    if (outcomeEnum == MutationOutcome::Accepted) {
        // All an `accepted` can honestly say: re-read the library. Nothing was
        // parsed from the response or written locally, so the view is stale.
        emit libraryRefreshRecommended();
    } else if (!reason.isEmpty()) {
        emit failure(reason);
    }
    emit busyChanged();
}

// ── The verbs ──
// Each is `if (auto* m = ensureService()) m->…`, so a signed-out app gets the
// service's one-sentence refusal on the settled signal, not a silent no-op. The
// [[nodiscard]] bool is ignored because the settlement arrives as a signal anyway.

void SunoMutationsSection::setClipVisibility(const QString& clipId, const bool isPublic) {
    if (auto* m = ensureService()) {
        (void)m->setClipVisibility(clipId, isPublic);
    }
}

void SunoMutationsSection::setClipRemixPermission(const QString& clipId, const bool canRemix) {
    if (auto* m = ensureService()) {
        (void)m->setClipRemixPermission(clipId, canRemix);
    }
}

void SunoMutationsSection::setClipShowRemixes(const QString& clipId, const bool showRemix) {
    if (auto* m = ensureService()) {
        (void)m->setClipShowRemixes(clipId, showRemix);
    }
}

void SunoMutationsSection::setClipFeedback(const QString& clipId, const QString& reason) {
    if (auto* m = ensureService()) {
        (void)m->setClipFeedbackState(clipId, reason);
    }
}

void SunoMutationsSection::shareClip(const QString& clipId, const QString& contentType) {
    if (auto* m = ensureService()) {
        (void)m->requestShareLink(clipId, contentType);
    }
}

void SunoMutationsSection::setPlaylistMetadata(const QString& playlistId, const QString& name,
                                                const QString& description) {
    if (auto* m = ensureService()) {
        (void)m->setPlaylistMetadata(playlistId, name, description);
    }
}

void SunoMutationsSection::updatePlaylistClips(const QString& playlistId, const QString& updateType,
                                                const QVariantMap& metadata) {
    // The refusal can only happen here: the service takes the enum, so an unmapped
    // string could only be sent by guessing a member — the old fallthrough sent
    // `Add` with empty metadata, a real mutation nobody asked for.
    // `playlistUpdateTypeFrom` mirrors the captured enum, so no second owner drifts.
    const auto type = playlistUpdateTypeFrom(updateType);
    if (!type) {
        // Through the single emit path, so a local refusal looks exactly like a
        // service-side one: settled signal, outcome `refused`, reason in the error
        // channel. Before the service, since a bad argument is bad either way. The
        // offending string is caller text and is never echoed.
        settle(static_cast<int>(MutationVerb::PlaylistUpdateClips), playlistId,
               static_cast<int>(MutationOutcome::Refused),
               QStringLiteral("That kind of playlist change is not one of "
                              "add, remove, remove_by_id or reorder, so "
                              "nothing was sent."));
        return;
    }
    auto* m = ensureService();
    if (!m) {
        return;
    }
    // QVariantMap -> QJsonObject, verbatim: the capture only establishes that
    // `metadata` is an object, so nothing inside is named or interpreted.
    QJsonObject json;
    for (auto it = metadata.constBegin(); it != metadata.constEnd(); ++it) {
        json.insert(it.key(), QJsonValue::fromVariant(it.value()));
    }
    (void)m->updatePlaylistClips(playlistId, *type, json);
}

void SunoMutationsSection::addClipsToPlaylist(const QString& playlistId,
                                               const QStringList& clipIds) {
    if (auto* m = ensureService()) {
        (void)m->addClipsToPlaylist(playlistId, clipIds);
    }
}

void SunoMutationsSection::removeClipsFromPlaylist(const QString& playlistId,
                                                    const QStringList& clipIds) {
    if (auto* m = ensureService()) {
        (void)m->removeClipsFromPlaylist(playlistId, clipIds);
    }
}

void SunoMutationsSection::reorderPlaylistTracks(const QString& playlistId,
                                                  const QVariantList& positions) {
    auto* m = ensureService();
    if (!m) {
        return;
    }
    // Elements forwarded as given. The capture says `positions` is an array and
    // nothing about its elements, so no element is validated or reshaped here.
    QJsonArray json;
    for (const QVariant& position : positions) {
        json.append(QJsonValue::fromVariant(position));
    }
    (void)m->reorderPlaylistTracks(playlistId, json);
}

void SunoMutationsSection::setPlaylistCoverImage(const QString& playlistId,
                                                  const QString& imageId) {
    if (auto* m = ensureService()) {
        (void)m->setPlaylistCoverImage(playlistId, imageId);
    }
}

void SunoMutationsSection::setClipTrashed(const QStringList& clipIds, const bool trashed) {
    if (auto* m = ensureService()) {
        (void)m->setClipsTrashed(clipIds, trashed);
    }
}

void SunoMutationsSection::setPlaylistTrashed(const QString& playlistId, const bool trashed) {
    if (auto* m = ensureService()) {
        (void)m->setPlaylistTrashed(playlistId, trashed);
    }
}

void SunoMutationsSection::setClipReaction(const QString& clipId, const QString& reaction) {
    // The captured vocabulary is exactly LIKE/DISLIKE/null (§5.13). "" clears.
    // Any other string is refused through the single emit path rather than
    // guessed onto a member the caller did not ask for.
    std::optional<vc::suno::ReactionType> parsed;
    if (reaction == QLatin1String("LIKE")) {
        parsed = vc::suno::ReactionType::Like;
    } else if (reaction == QLatin1String("DISLIKE")) {
        parsed = vc::suno::ReactionType::Dislike;
    } else if (!reaction.isEmpty()) {
        settle(static_cast<int>(MutationVerb::UpdateReactionType), clipId,
               static_cast<int>(MutationOutcome::Refused),
               QStringLiteral("A reaction must be LIKE, DISLIKE or empty to clear it, "
                              "so nothing was sent."));
        return;
    }
    if (auto* m = ensureService()) {
        (void)m->setReaction(clipId, parsed);
    }
}

void SunoMutationsSection::createPlaylist(const QString& name, const QString& description) {
    if (auto* m = ensureService()) {
        (void)m->createPlaylist(name, description);
    }
}

} // namespace qml_bridge
