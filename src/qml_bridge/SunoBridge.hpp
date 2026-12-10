#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqml.h>
#include <cstddef>
#include <memory>
#include "QmlSingletonBridge.hpp"
#include "suno/SunoNotificationService.hpp"

namespace vc {
namespace suno {
class SunoController;
class SunoClient;
class SunoExploreService;
class SunoNotificationService;
class SunoPlaylistService;
class SunoGenerationService;
class SunoClipDetailService;
class SunoAudioUploadService;
class SunoAlbumsService;
class SunoHooksService;
class SunoPersonaService;
class SunoStemService;
class SunoSearchService;
class SunoPreferencesService;
class SunoFreeReadsService;
class SunoCoverArtService;
namespace auth {
class SunoOAuthLoopback;
}
} // namespace suno
} // namespace vc

namespace qml_bridge {

class SunoMutationsSection;
class SunoDownloadSection;

class SunoBridge : public QObject,
                   public QmlSingletonBridge<SunoBridge, SingletonPolicy::CachedUnparented> {
    friend class QmlSingletonBridge<SunoBridge, SingletonPolicy::CachedUnparented>;
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QVariantList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(bool hasMorePages READ hasMorePages NOTIFY hasMorePagesChanged)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY currentPageChanged)
    Q_PROPERTY(QVariantList chatHistory READ chatHistory NOTIFY chatHistoryChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(bool isAuthenticated READ isAuthenticated NOTIFY authenticationChanged)
    Q_PROPERTY(QString googleLoginState READ googleLoginState NOTIFY googleLoginStateChanged)
    Q_PROPERTY(QString googleLoginError READ googleLoginError NOTIFY googleLoginErrorChanged)
    Q_PROPERTY(QString sunoMcpSignInState READ sunoMcpSignInState NOTIFY sunoMcpSignInChanged)
    Q_PROPERTY(QString sunoMcpSignInError READ sunoMcpSignInError NOTIFY sunoMcpSignInChanged)
    Q_PROPERTY(QString authFailureKind READ authFailureKind NOTIFY authFailureKindChanged)
    Q_PROPERTY(
            bool googleLoginAvailable READ googleLoginAvailable NOTIFY googleLoginAvailableChanged)
    Q_PROPERTY(QVariantList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(int credits READ credits NOTIFY billingInfoChanged)
    // A past-due subscription still answers `is_active`, so `credits` alone cannot
    // tell a lapsed card (app HAR 2026-11-26 [T1]).
    Q_PROPERTY(bool billingPastDue READ billingPastDue NOTIFY billingInfoChanged)
    Q_PROPERTY(QString planName READ planName NOTIFY billingInfoChanged)
    Q_PROPERTY(QString userName READ userName NOTIFY accountInfoChanged)
    // NOTIFY, not CONSTANT: the verdict depends on the /api/session/ flag map,
    // which arrives after the bridge exists.
    Q_PROPERTY(bool generationAvailable READ generationAvailable NOTIFY generationAvailableChanged)
    // `generationCaptchaRequired` is what the UI branches on: preflight answers
    // `required: true` (Cloudflare Turnstile), so a tokenless submit is refused.
    // `clipDetail`: ancestry, remix count, comments, similar clips. An unreadable
    // section is absent, never a blank that replaces the clip on screen.
    Q_PROPERTY(QVariantMap clipDetail READ clipDetail NOTIFY clipDetailChanged)
    Q_PROPERTY(QString generationState READ generationState NOTIFY generationStateChanged)
    Q_PROPERTY(QString generationError READ generationError NOTIFY generationErrorChanged)
    Q_PROPERTY(bool generationCaptchaRequired READ generationCaptchaRequired NOTIFY
                       generationCaptchaRequiredChanged)
    Q_PROPERTY(QString generationUnavailableReason READ generationUnavailableReason NOTIFY
                       generationAvailableChanged)
    /// Why each gated surface is held: one map per surface naming the resolution
    /// step holding it. Keys: `gate`, `title`, `area`, `status` (`available` /
    /// `server-gated` / `locally-disabled` / `evidence-blocked` / `excluded`),
    /// `available`, `evidence`, `serverFlags`, `note`, `reason`.
    Q_PROPERTY(QVariantList gateStatuses READ gateStatuses NOTIFY gateStatusesChanged)
    Q_PROPERTY(QString generationStatus READ generationStatus NOTIFY generationStatusChanged)
    Q_PROPERTY(bool audioUploadBusy READ audioUploadBusy NOTIFY audioUploadChanged)
    Q_PROPERTY(int audioUploadProgress READ audioUploadProgress NOTIFY audioUploadChanged)
    Q_PROPERTY(QString audioUploadStatus READ audioUploadStatus NOTIFY audioUploadChanged)
    Q_PROPERTY(QString audioUploadError READ audioUploadError NOTIFY audioUploadChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString downloadStatus READ downloadStatus NOTIFY downloadStatusChanged)
    Q_PROPERTY(QVariantList discover READ discover NOTIFY discoverChanged)
    Q_PROPERTY(bool discoverLoading READ discoverLoading NOTIFY discoverLoadingChanged)
    Q_PROPERTY(bool discoverHasMore READ discoverHasMore NOTIFY discoverHasMoreChanged)
    Q_PROPERTY(bool discoverLoaded READ discoverLoaded NOTIFY discoverLoadedChanged)
    Q_PROPERTY(QString discoverError READ discoverError NOTIFY discoverErrorChanged)
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY notificationsChanged)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadCountChanged)
    Q_PROPERTY(
            bool notificationsLoading READ notificationsLoading NOTIFY notificationsLoadingChanged)
    Q_PROPERTY(QString notificationsError READ notificationsError NOTIFY notificationsErrorChanged)
    /// Last settled notification verb (`verb`, `outcome`, `reason`), empty until
    /// one settles. QML maps it to a fixed sentence; never render its fields.
    Q_PROPERTY(QVariantMap lastSettle READ lastSettle NOTIFY lastSettleChanged)
    /// Fixed sentence for the last settle, empty when accepted or none. Computed
    /// in C++ because reading a QVariantMap member crashed qmlcachegen AOT
    /// (Qt 6.12).
    Q_PROPERTY(QString settleMessage READ settleMessage NOTIFY lastSettleChanged)

    // ── Playlists (read side) ──
    // Writes live on this singleton (`addClipsToPlaylist` and friends).
    Q_PROPERTY(QVariantList playlists READ playlists NOTIFY playlistsChanged)
    Q_PROPERTY(bool playlistsLoading READ playlistsLoading NOTIFY playlistsLoadingChanged)
    Q_PROPERTY(QString playlistsError READ playlistsError NOTIFY playlistsErrorChanged)
    Q_PROPERTY(QVariantList playlistClips READ playlistClips NOTIFY playlistClipsChanged)
    Q_PROPERTY(QString openPlaylistId READ openPlaylistId NOTIFY playlistChanged)
    Q_PROPERTY(QString openPlaylistName READ openPlaylistName NOTIFY playlistChanged)
    Q_PROPERTY(bool playlistHasMore READ playlistHasMore NOTIFY playlistHasMoreChanged)

    /// Both layers must permit: the `SunoLibraryMutations` client switch (off until
    /// a success response is captured) and the owning `FeatureGate` verdict.
    /// Read-only counterpart of the per-subject result channel.
    Q_PROPERTY(bool mutationsAvailable READ mutationsAvailable NOTIFY mutationsAvailableChanged)
    /// Names which of the two layers refused, and why. Never a bare "disabled".
    Q_PROPERTY(QString mutationsUnavailableReason READ mutationsUnavailableReason NOTIFY
                       mutationsAvailableChanged)
    /// True while at least one mutation is waiting for its reply.
    Q_PROPERTY(bool mutationsBusy READ mutationsBusy NOTIFY mutationsBusyChanged)

    // ── Browse surfaces ──
    // Albums, Hooks, Personas, omniSearch, Listen-for-Credits (read side),
    // challenge progress and cover-art suggestions. These services existed and
    // were tested but had no bridge or UI; each group has one NOTIFY signal
    // covering its list, flags and error, and rows are the server's own fields
    // converted verbatim (no invented schema).
    Q_PROPERTY(QVariantList albums READ albums NOTIFY albumsChanged)
    Q_PROPERTY(bool albumsLoading READ albumsLoading NOTIFY albumsChanged)
    Q_PROPERTY(QString albumsError READ albumsError NOTIFY albumsChanged)
    Q_PROPERTY(QVariantList userHooks READ userHooks NOTIFY hooksChanged)
    Q_PROPERTY(QVariantList likedHooks READ likedHooks NOTIFY hooksChanged)
    Q_PROPERTY(QVariantList suggestedHooks READ suggestedHooks NOTIFY hooksChanged)
    Q_PROPERTY(bool hooksLoading READ hooksLoading NOTIFY hooksChanged)
    Q_PROPERTY(QString hooksError READ hooksError NOTIFY hooksChanged)
    Q_PROPERTY(QVariantList personas READ personas NOTIFY personasChanged)
    Q_PROPERTY(bool personasLoading READ personasLoading NOTIFY personasChanged)
    Q_PROPERTY(bool personaCreating READ personaCreating NOTIFY personasChanged)
    Q_PROPERTY(QString personasError READ personasError NOTIFY personasChanged)
    /// Stem state: `processed_clip_id`, `status`, `vocal_audio_url` (empty until
    /// the server reports the finished stem).
    Q_PROPERTY(QVariantMap stemState READ stemState NOTIFY stemChanged)
    Q_PROPERTY(bool stemBusy READ stemBusy NOTIFY stemChanged)
    Q_PROPERTY(QString stemError READ stemError NOTIFY stemChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(QVariantList searchSuggestions READ searchSuggestions NOTIFY searchChanged)
    Q_PROPERTY(QString searchFeedTitle READ searchFeedTitle NOTIFY searchChanged)
    Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY searchChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchChanged)
    /// Listen-for-Credits summary object, verbatim (tasks/credits counters).
    /// Read-only: submit is captcha-gated server-side and is never attempted.
    Q_PROPERTY(QVariantMap listenSummary READ listenSummary NOTIFY listenChanged)
    Q_PROPERTY(QVariantMap challengeProgress READ challengeProgress NOTIFY listenChanged)
    Q_PROPERTY(bool listenLoading READ listenLoading NOTIFY listenChanged)
    Q_PROPERTY(QString listenError READ listenError NOTIFY listenChanged)
    /// Cover-art suggestions: `{slug, label, prompt}` rows, raw.
    Q_PROPERTY(QVariantList coverArtSuggestions READ coverArtSuggestions NOTIFY coverArtChanged)
    /// Last generated cover image: `image_url`, `image_s3_id`, `upload_id`.
    /// `image_s3_id` is what `setPlaylistCoverImage` consumes.
    Q_PROPERTY(QVariantMap coverArtImage READ coverArtImage NOTIFY coverArtChanged)
    Q_PROPERTY(bool coverArtBusy READ coverArtBusy NOTIFY coverArtChanged)
    Q_PROPERTY(QString coverArtError READ coverArtError NOTIFY coverArtChanged)

public:
    explicit SunoBridge(QObject* parent = nullptr);
    ~SunoBridge() override;
    static void setSunoController(vc::suno::SunoController* controller);

    bool loading() const;
    QVariantList clips() const;
    bool hasMorePages() const;
    int currentPage() const;
    QVariantList chatHistory() const;
    QString filterText() const { return filterText_; }
    void setFilterText(const QString& filter);
    int credits() const;
    bool billingPastDue() const;
    QString planName() const;
    QString userName() const;
    bool isAuthenticated() const;
    QString googleLoginState() const;
    QString googleLoginError() const;
    /// "idle" | "starting" | "waiting" | "authorized" (T0356a).
    QString sunoMcpSignInState() const;
    /// Empty unless the last MCP sign-in attempt failed; a safe sentence.
    QString sunoMcpSignInError() const;
    QString authFailureKind() const;
    bool googleLoginAvailable() const;
    QVariantList models() const;
    bool generationAvailable() const;
    QVariantMap clipDetail() const;
    QString generationState() const;
    QString generationError() const;
    bool generationCaptchaRequired() const;
    /// Why generation is unavailable, naming the resolution step holding it.
    QString generationUnavailableReason() const;
    QVariantList gateStatuses() const;
    QString generationStatus() const;
    bool audioUploadBusy() const;
    int audioUploadProgress() const;
    QString audioUploadStatus() const;
    QString audioUploadError() const;
    QString statusMessage() const;
    QString errorMessage() const;
    QString downloadStatus() const;
    QVariantList discover() const;
    bool discoverLoading() const;
    bool discoverHasMore() const;
    bool discoverLoaded() const;
    QString discoverError() const;
    QVariantList notifications() const;
    int unreadCount() const;
    bool notificationsLoading() const;
    QString notificationsError() const;
    QVariantMap lastSettle() const { return lastSettle_; }
    [[nodiscard]] QString settleMessage() const;
    QVariantList playlists() const;
    bool playlistsLoading() const;
    QString playlistsError() const;
    QVariantList playlistClips() const;
    QString openPlaylistId() const;
    QString openPlaylistName() const;
    bool playlistHasMore() const;
    bool mutationsAvailable() const;
    QString mutationsUnavailableReason() const;
    bool mutationsBusy() const;
    QVariantList albums() const { return albums_; }
    bool albumsLoading() const;
    QString albumsError() const { return albumsError_; }
    QVariantList userHooks() const { return userHooks_; }
    QVariantList likedHooks() const { return likedHooks_; }
    QVariantList suggestedHooks() const { return suggestedHooks_; }
    bool hooksLoading() const;
    QString hooksError() const { return hooksError_; }
    QVariantList personas() const { return personas_; }
    bool personasLoading() const;
    bool personaCreating() const;
    QString personasError() const { return personasError_; }
    QVariantMap stemState() const { return stemState_; }
    bool stemBusy() const;
    QString stemError() const { return stemError_; }
    QVariantList searchResults() const { return searchResults_; }
    QVariantList searchSuggestions() const { return searchSuggestions_; }
    QString searchFeedTitle() const { return searchFeedTitle_; }
    bool searchLoading() const;
    QString searchError() const { return searchError_; }
    QVariantMap listenSummary() const { return listenSummary_; }
    QVariantMap challengeProgress() const { return challengeProgress_; }
    bool listenLoading() const;
    QString listenError() const { return listenError_; }
    QVariantList coverArtSuggestions() const { return coverArtSuggestions_; }
    QVariantMap coverArtImage() const { return coverArtImage_; }
    bool coverArtBusy() const;
    QString coverArtError() const { return coverArtError_; }

public slots:
    Q_INVOKABLE void generate(const QString& prompt, const QString& tags, bool instrumental,
                              const QString& model);
    Q_INVOKABLE void uploadAudio(const QString& localFilePath);
    Q_INVOKABLE void refreshLibrary(int page = 1);
    Q_INVOKABLE void requestNextLibraryPage();
    Q_INVOKABLE void searchLibrary(const QString& searchText);
    Q_INVOKABLE void playClip(const QString& clipId);
    Q_INVOKABLE void downloadClip(const QString& clipId);
    Q_INVOKABLE void downloadClips(const QStringList& clipIds);
    Q_INVOKABLE void sendChatMessage(const QString& message, const QString& workspaceId = {});
    Q_INVOKABLE void fetchChatHistory();
    void clearLoading();
    Q_INVOKABLE void beginGoogleSignIn();
    Q_INVOKABLE void importSessionFromBrowser();
    /// T0356(a): the official Suno OAuth 2.0 loopback sign-in (MCP lane).
    Q_INVOKABLE void beginSunoMcpSignIn();
    Q_INVOKABLE void cancelGoogleSignIn();
    Q_INVOKABLE void signOutSuno();
    Q_INVOKABLE void refreshAccount();
    Q_INVOKABLE void refreshDiscover();
    Q_INVOKABLE void loadMoreDiscover();
    Q_INVOKABLE void refreshNotifications();
    /// Preflight then submit; with a challenge outstanding it emits
    /// `generationCaptchaRequired` and stops.
    Q_INVOKABLE void submitGeneration(const QString& prompt, const QString& tags,
                                      const QString& title, bool instrumental,
                                      const QString& model, const QString& captchaToken);
    /// Same submit with the two parameters the simple form hides:
    /// `title` (empty derives from the prompt) and `negativeTags`.
    Q_INVOKABLE void submitGenerationFull(const QString& prompt, const QString& tags,
                                          const QString& title, const QString& negativeTags,
                                          bool instrumental, const QString& model,
                                          const QString& captchaToken);
    /// Browse surfaces (see the property block). All are no-ops until signed in.
    Q_INVOKABLE void refreshAlbums();
    Q_INVOKABLE void refreshHooks();
    Q_INVOKABLE void refreshPersonas();
    /// Spends credits (`POST /persona/create/`): needs the root clip and the
    /// processed vocal-stem id from `submitStem`. Refused locally without both.
    Q_INVOKABLE void createPersona(const QString& rootClipId, const QString& voxAudioId,
                                   const QString& name, const QString& description, bool isPublic,
                                   double vocalStartS, double vocalEndS, const QString& styles,
                                   const QStringList& clips);
    /// Vocal stem over a caller-selected range, then `pollStem` for the result.
    Q_INVOKABLE void submitStem(const QString& clipId, double vocalStartS, double vocalEndS);
    Q_INVOKABLE void pollStem(const QString& processedClipId);
    /// `POST /unified/search/omnisearch`. `completionMethod` is caller-supplied
    /// because no value was captured; the UI presets "enter".
    Q_INVOKABLE void omniSearch(const QString& term, const QString& completionMethod);
    /// Keystroke suggestions (`suggestion_size` 5, `content_size` 10).
    Q_INVOKABLE void suggestSearch(const QString& term);
    /// Listen-for-Credits reads (all six sections) plus challenge progress.
    Q_INVOKABLE void refreshListenCredits();
    Q_INVOKABLE void refreshCoverArtSuggestions();
    /// `POST /gen/prompt_image/`; the resulting `image_s3_id` feeds
    /// `setPlaylistCoverImage`.
    Q_INVOKABLE void generateCoverArt(const QString& prompt);
    /// Captured reaction write (`update_reaction_type`): "LIKE", "DISLIKE" or
    /// "" to clear. Anything else is refused locally before any request.
    Q_INVOKABLE void setClipReaction(const QString& clipId, const QString& reaction);
    /// `POST /playlist/create/`; the bridge re-reads the playlist list on accept.
    Q_INVOKABLE void createPlaylist(const QString& name, const QString& description);
    Q_INVOKABLE void refreshPlaylists();
    /// Open one playlist and reset `playlistClips` to its first page.
    Q_INVOKABLE void openPlaylist(const QString& playlistId);
    /// Append the next page of the open playlist. No-op when there is none.
    Q_INVOKABLE void requestNextPlaylistPage();
    /// Close the open playlist: clears `playlistClips` and the open id, so a
    /// view returns to the list without a second request.
    Q_INVOKABLE void closePlaylist();
    /// Ask for the open clip's ancestry, remixes, comments and similar tracks.
    Q_INVOKABLE void loadClipDetail(const QString& clipId);
    Q_INVOKABLE void markAllNotificationsRead();

    // ── Library & playlist mutations ──
    // Thin forwarders: `SunoLibraryMutations` owns the wire format
    // (ENDPOINT-INVENTORY §5.9), so no body is assembled here.
    // No like/unlike invokables: no captured contract exists, so adding one would
    // invent a route (SunoLibraryMutations.hpp, SunoEndpoints.hpp). Trash/restore
    // is captured (UI-07 [T1]) and is exposed below.
    // While `mutationsAvailable` is false each of these settles as `refused` with
    // a reason. None returns synchronously: the per-subject signals below are the
    // result channel.
    Q_INVOKABLE void setClipVisibility(const QString& clipId, bool isPublic);
    Q_INVOKABLE void setClipRemixPermission(const QString& clipId, bool canRemix);
    Q_INVOKABLE void setClipShowRemixes(const QString& clipId, bool showRemix);
    /// `feedbackReason` is passed through verbatim: the capture fixes the field's
    /// type but names no members, so nothing here validates it.
    Q_INVOKABLE void setClipFeedback(const QString& clipId, const QString& reason);
    /// Mints a share link server-side. No success response was captured, so
    /// nothing reads a URL: the UI must not present a link.
    Q_INVOKABLE void shareClip(const QString& clipId, const QString& contentType);
    Q_INVOKABLE void setPlaylistMetadata(const QString& playlistId, const QString& name,
                                         const QString& description);
    /// `updateType` must be `"add"`, `"remove"`, `"remove_by_id"` or `"reorder"`;
    /// anything else is refused locally (`playlistMutationSettled`, outcome
    /// `refused`) rather than mapped onto a member the caller did not ask for.
    /// `metadata` is forwarded verbatim: its contents were never captured.
    Q_INVOKABLE void updatePlaylistClips(const QString& playlistId, const QString& updateType,
                                         const QVariantMap& metadata);
    Q_INVOKABLE void addClipsToPlaylist(const QString& playlistId, const QStringList& clipIds);
    Q_INVOKABLE void removeClipsFromPlaylist(const QString& playlistId, const QStringList& clipIds);
    Q_INVOKABLE void reorderPlaylistTracks(const QString& playlistId,
                                           const QVariantList& positions);
    Q_INVOKABLE void setPlaylistCoverImage(const QString& playlistId, const QString& imageId);
    /// POST /api/gen/trash — UI-07 [T1]. Batch: one settled result, subject =
    /// first clip id. `trashed` false restores.
    Q_INVOKABLE void setClipTrashed(const QStringList& clipIds, bool trashed);
    /// POST /api/playlist/v2/{id}/trash — UI-07 [T1] (PlaylistTrashV2).
    /// `trashed` false recovers. Preferred over the legacy 204 trash route.
    Q_INVOKABLE void setPlaylistTrashed(const QString& playlistId, bool trashed);

signals:
    void loadingChanged();
    void clipsChanged();
    void hasMorePagesChanged();
    void currentPageChanged();
    void chatHistoryChanged();
    void generationStarted();
    void filterTextChanged();
    void billingInfoChanged();
    void accountInfoChanged();
    void authenticationChanged();
    void googleLoginStateChanged();
    void googleLoginErrorChanged();
    void sunoMcpSignInChanged();
    void authFailureKindChanged();
    void googleLoginAvailableChanged();
    void authenticationFailed(const QString& reason);
    void modelsChanged();
    /// Gate verdict (and reason string) changed: server flag map arrived or the
    /// account went away.
    void generationAvailableChanged();
    /// Kept separate from `generationAvailableChanged` so a diagnostics surface
    /// does not have to couple to one gate's verdict.
    void gateStatusesChanged();
    void generationStatusChanged();
    void clipDetailChanged();
    void generationStateChanged();
    void generationErrorChanged();
    void generationCaptchaRequiredChanged();
    void generationClipsReady(const QVariantList& clips);
    void audioUploadChanged();
    void statusMessageChanged();
    void errorMessageChanged();
    void downloadStatusChanged();
    void discoverChanged();
    void discoverLoadingChanged();
    void discoverHasMoreChanged();
    void discoverLoadedChanged();
    void discoverErrorChanged();
    void notificationsChanged();
    void unreadCountChanged();
    void notificationsLoadingChanged();
    void notificationsErrorChanged();
    void lastSettleChanged();
    void playlistsChanged();
    void playlistsLoadingChanged();
    void playlistsErrorChanged();
    void playlistClipsChanged();
    /// Open playlist changed identity or name (or its first page disagreed with
    /// the list row).
    void playlistChanged();
    void playlistHasMoreChanged();
    /// One clip's audio is on disk, tagged and sidecarred. Fires per clip of a
    /// batch, unlike the single `downloadStatus` string.
    void clipSaved(const QString& clipId, const QString& savedPath);
    /// One clip was REFUSED, with the id. Without this a batch refusal collapses
    /// into one id-less string and the rejected card sits on "Saving" forever.
    /// `reason` is the download layer's own sentence, passed through verbatim.
    void clipSaveRefused(const QString& clipId, const QString& reason);

    /// Third terminal arm (failed/cancelled), with the clip id (T0168). A transfer
    /// that dies mid-flight produces neither `clipSaved` nor `clipSaveRefused`, so
    /// the only channel was `downloadStatus`, which names clips by title — and
    /// parsing that back out misattributed failures on duplicate titles.
    /// `state` is the int value of `DownloadState` (QML cannot take the enum).
    void clipDownloadSettled(const QString& clipId, int state, const QString& reason);

    // ── Mutation result channel ──
    // One signal per subject, carrying the id. A 40-clip playlist batch produces
    // one `playlistMutationSettled`; per-clip verbs produce one each. Deliberately
    // no aggregate "N of M failed" string — see `clipSaveRefused`.

    /// One clip-scoped mutation reached a terminal state. `verb` is machine-
    /// readable (`set-visibility`, ...); `outcome` is `accepted` / `refused` /
    /// `rejected` / `failed`.
    /// `accepted` means the server returned 2xx, NOT that the clip is in the
    /// requested state: no success body was ever captured, so a UI must re-read.
    void clipMutationSettled(const QString& clipId, const QString& verb, const QString& outcome,
                             const QString& reason);
    /// The same, for the six playlist-scoped verbs, keyed by playlist id.
    void playlistMutationSettled(const QString& playlistId, const QString& verb,
                                 const QString& outcome, const QString& reason);
    /// Fired alongside `accepted`: with no captured response shape, re-reading the
    /// library is the only way to learn the real state.
    void libraryRefreshRecommended();
    void mutationsAvailableChanged();
    void mutationsBusyChanged();
    void albumsChanged();
    void hooksChanged();
    void personasChanged();
    void stemChanged();
    void searchChanged();
    void listenChanged();
    void coverArtChanged();

private slots:
    void onLibraryUpdated();
    void onLibraryFetchFailed(const QString& reason);
    void onAuthenticationFailed(const QString& reason);
    void onDiscoverReset();
    void onDiscoverPageReady();
    void onDiscoverLoadingChanged();
    void onDiscoverHasMoreChanged();
    void onDiscoverFailed(const QString& reason);
    void onNotificationsChanged();
    void onUnreadCountChanged();
    void onNotificationsLoadingChanged();
    void onNotificationsErrorChanged(const QString& reason);
    void onNotificationSettled(const vc::suno::SunoNotificationService::NotificationResult& result);

private:
    void wireControllerSignals();
    void updateFilteredClips();
    void updateModelCatalog();
    void setStatusMessage(const QString& message);
    void setErrorMessage(const QString& message);
    void ensureExploreService();
    void destroyExploreService();
    void ensureNotificationService();
    void destroyNotificationService();
    void ensureClipDetailService();
    void onClipDetailChanged();
    void destroyClipDetailService();
    void ensureGenerationService();
    void setGenerationError(const QString& message);
    void destroyGenerationService();
    void ensurePlaylistService();
    void destroyPlaylistService();
    void onPlaylistsReset();
    void onPlaylistsReady();
    void onPlaylistReset();
    void onPlaylistPageReady();
    void onPlaylistLoadingChanged();
    void onPlaylistFailed(const QString& message);
    void rememberPlaylistClips();
    void onPlaylistPageTail();
    void setPlaylistsError(const QString& message);
    void ensureAudioUploadService();
    void destroyAudioUploadService();
    // Browse services: lazily built on the signed-in client, torn down with it.
    void ensureBrowseServices();
    void destroyBrowseServices();
    void onAlbumsChanged();
    void onHooksChanged();
    void onPersonasChanged();
    void onStemChanged();
    void onSearchChanged();
    void onListenChanged();
    void onFreeReadsChanged();
    void onCoverArtChanged();
    void setDiscoverError(const QString& message);
    void setNotificationsError(const QString& message);
    QString clipTitle(const QString& clipId) const;
    void startLoadingWatchdog();
    void stopLoadingWatchdog();

    static vc::suno::SunoController* s_controller;
    static vc::suno::SunoClient* s_client;

    QVariantList clips_;
    QVariantList allClips_;
    QVariantList chatHistory_;
    QVariantList modelCatalog_;
    QVariantList discover_;
    QVariantList notifications_;
    QVariantList playlists_;
    QVariantList playlistClips_;
    QString playlistsError_;
    QString currentPlaylistId_;
    QString currentPlaylistName_;
    QString filterText_;
    QString generationStatus_;
    QString statusMessage_;
    QString errorMessage_;
    QString discoverError_;
    QString notificationsError_;
    QVariantMap lastSettle_;
    vc::suno::SunoExploreService* exploreService_{nullptr};
    vc::suno::SunoNotificationService* notificationService_{nullptr};
    vc::suno::SunoPlaylistService* playlistService_{nullptr};
    vc::suno::SunoGenerationService* generationService_{nullptr};
    vc::suno::SunoClipDetailService* clipDetailService_{nullptr};
    /// Lazily built: owns a loopback listener only while a sign-in is in flight.
    std::unique_ptr<vc::suno::auth::SunoOAuthLoopback> sunoMcpSignIn_;
    QString sunoMcpSignInState_{QStringLiteral("idle")};
    QString sunoMcpSignInError_;
    QVariantMap clipDetail_;
    QString generationError_;
    QString pendingPrompt_;
    QString pendingTags_;
    QString pendingTitle_;
    QString pendingModel_;
    QString pendingNegativeTags_;
    QString pendingCaptchaToken_;
    bool pendingInstrumental_{false};
    bool generationCaptchaRequired_{false};
    vc::suno::SunoAudioUploadService* audioUploadService_{nullptr};
    // Browse state (converted verbatim from the services' raw objects).
    QVariantList albums_;
    QString albumsError_;
    QVariantList userHooks_;
    QVariantList likedHooks_;
    QVariantList suggestedHooks_;
    QString hooksError_;
    QVariantList personas_;
    QString personasError_;
    QVariantMap stemState_;
    QString stemError_;
    QVariantList searchResults_;
    QVariantList searchSuggestions_;
    QString searchFeedTitle_;
    QString searchError_;
    QVariantMap listenSummary_;
    QVariantMap challengeProgress_;
    QString listenError_;
    QVariantList coverArtSuggestions_;
    QVariantMap coverArtImage_;
    QString coverArtError_;
    vc::suno::SunoAlbumsService* albumsService_{nullptr};
    vc::suno::SunoHooksService* hooksService_{nullptr};
    vc::suno::SunoPersonaService* personaService_{nullptr};
    vc::suno::SunoStemService* stemService_{nullptr};
    vc::suno::SunoSearchService* searchService_{nullptr};
    vc::suno::SunoPreferencesService* preferencesService_{nullptr};
    vc::suno::SunoFreeReadsService* freeReadsService_{nullptr};
    vc::suno::SunoCoverArtService* coverArtService_{nullptr};
    /// Mutation surface: service lifetime, the verbs and settled-result routing.
    SunoMutationsSection* mutations_{nullptr};
    /// Download surface: downloader borrow, per-clip status, save-vs-play latch
    /// and batch refusal accounting.
    SunoDownloadSection* downloads_{nullptr};
    bool loading_{false};
    bool hasMorePages_{false};
    bool discoverLoading_{false};
    bool discoverHasMore_{false};
    bool discoverLoaded_{false};
    bool notificationsLoading_{false};
    bool playlistHasMore_{false};
    int unreadCount_{0};
    bool controllerSignalsWired_{false};
    int currentPage_{1};
    std::size_t clientErrorConnectionId_{0};
    QTimer searchDebounce_;
    QString searchDebounceText_;
    QTimer loadingWatchdog_;
};

} // namespace qml_bridge
