#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace vc {
namespace suno {
class SunoClient;
class SunoController;
class SunoLibraryMutations;
} // namespace suno
} // namespace vc

namespace qml_bridge {

/// The library-and-playlist mutation surface: one service's lifetime, the captured
/// verbs and the routing of a settled result. `SunoLibraryMutations` still owns
/// every request body, so the wire format keeps exactly one owner.
/// This layer adds only: service lifetime (torn down on sign-out), routing a result
/// to the clip- or playlist-scoped signal, and a sentence where nothing is attached.
/// It does NOT assemble JSON, validate never-captured enum members, or write the DB.
class SunoMutationsSection : public QObject {
    Q_OBJECT

public:
    explicit SunoMutationsSection(QObject* parent = nullptr);
    ~SunoMutationsSection() override;

    /// Point at a controller and its client. The gate resolver is re-pointed, not
    /// re-created: it lives in `SunoAccountManager`, which is replaced on every
    /// sign-in, so a construction-time pointer would dangle.
    void attach(vc::suno::SunoController* controller, vc::suno::SunoClient* client);

    /// Drops the service: an object that outlives the account must not keep a
    /// resolver pointer into a destroyed `SunoAccountManager`.
    void detach();

    /// The resolver's verdict moved: the availability pair changed and busy did
    /// not, so `busyChanged` is deliberately not emitted.
    void onGatesChanged();

    bool available() const;
    QString unavailableReason() const;
    bool busy() const;

    void setClipVisibility(const QString& clipId, bool isPublic);
    void setClipRemixPermission(const QString& clipId, bool canRemix);
    void setClipShowRemixes(const QString& clipId, bool showRemix);
    void setClipFeedback(const QString& clipId, const QString& reason);
    void shareClip(const QString& clipId, const QString& contentType);
    void setPlaylistMetadata(const QString& playlistId, const QString& name,
                             const QString& description);
    void updatePlaylistClips(const QString& playlistId, const QString& updateType,
                             const QVariantMap& metadata);
    void addClipsToPlaylist(const QString& playlistId, const QStringList& clipIds);
    void removeClipsFromPlaylist(const QString& playlistId, const QStringList& clipIds);
    void reorderPlaylistTracks(const QString& playlistId, const QVariantList& positions);
    void setPlaylistCoverImage(const QString& playlistId, const QString& imageId);
    void setClipTrashed(const QStringList& clipIds, bool trashed);
    void setPlaylistTrashed(const QString& playlistId, bool trashed);
    /// `reaction` is "LIKE", "DISLIKE" or "" (clear). Anything else is refused
    /// locally through the settled signal, never mapped onto a member.
    void setClipReaction(const QString& clipId, const QString& reaction);
    void createPlaylist(const QString& name, const QString& description);

signals:
    void availabilityChanged();
    void busyChanged();
    void clipSettled(const QString& clipId, const QString& verb, const QString& outcome,
                     const QString& reason);
    void playlistSettled(const QString& playlistId, const QString& verb, const QString& outcome,
                         const QString& reason);
    /// One `accepted` result: re-read the library, since nothing was parsed or
    /// written locally.
    void libraryRefreshRecommended();
    /// A refusal or rejection that deserves a visible home, or the control
    /// just silently does nothing.
    void failure(const QString& reason);

private:
    vc::suno::SunoLibraryMutations* ensureService();
    void ensureServiceForController();
    void attemptEnable();
    void destroyService();
    void settle(int verb, const QString& subjectId, int outcome, const QString& reason);

    vc::suno::SunoController* controller_{nullptr};
    vc::suno::SunoClient* client_{nullptr};
    vc::suno::SunoLibraryMutations* service_{nullptr};
};

} // namespace qml_bridge
