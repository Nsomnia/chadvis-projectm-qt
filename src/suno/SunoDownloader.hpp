/*
 * ChadVis - ProjectM 4.0 Qt Frontend
 * Copyright (c) 2026 Nsomnia
 */

#pragma once

#include <QObject>
#include <QString>
#include <QThread>
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "audio/AudioEngine.hpp"
#include "core/ConfigData.hpp"
#include "suno/DownloadQueue.hpp"
#include "suno/MangoLicense.hpp"
#include "suno/SunoClient.hpp"
#include "suno/SunoDatabase.hpp"
#include "suno/SunoModels.hpp"
#include "util/Result.hpp"

namespace fs = std::filesystem;

class QJsonDocument;

namespace vc::suno {

/// What the caller wants once the bytes are on disk. Save and play are separate
/// because a batch fetch must not hijack playback, while "download and play it"
/// must keep working.
enum class DownloadAction : int {
    /// Save, tag, sidecar. Never touches the playlist or the transport. Default:
    /// saving is the primitive, playing the exception.
    SaveOnly = 0,
    /// Save, then append to the playlist and select it.
    SaveAndPlay = 1,
};

/// A download request that was accepted. Bytes are moving unless
/// `reusedOnDisk` says the file was already there.
struct DownloadStarted {
    std::string clipId;
    DownloadAction action{DownloadAction::SaveOnly};
    bool reusedOnDisk{false};
};

/// High-level orchestration: resolves destinations, feeds the shared
/// DownloadQueue, then tags/sidecars finished files. Transfer mechanics
/// (retry/resume/concurrency) live in DownloadQueue.
///
/// The save/play seam: `download()` saves, `downloadAndPlay()` saves then plays.
/// The completion hook reads the requested action out of the pending record
/// rather than assuming playback — otherwise fetching N clips fires N
/// `jumpTo()` calls and audibly plays the batch.
/// One playable media form of a clip, and what it takes to use it.
struct MediaSelection {
    /// The URL to fetch.
    std::string url;
    /// The extension the fetched body is written with.
    std::string extension;
    /// True when the body is encrypted and needs a content key before it is
    /// audio. The captured progressive form always is.
    bool encrypted{false};
};

/// Fetches the content key for an encrypted body. Asynchronous because the key
/// comes from the server; the completion runs on the GUI thread that owns the
/// reply.
using ContentKeyFetcher =
    std::function<void(const std::string& clipId,
                       std::function<void(std::expected<ContentKey, QString>)> done)>;

class SunoDownloader : public QObject {
    Q_OBJECT

public:
    /// Production constructor. The queue adopts the controller-provided manager;
    /// ad-hoc per-download managers are banned.
    explicit SunoDownloader(SunoClient* client,
                            SunoDatabase& db,
                            AudioEngine* audioEngine,
                            QNetworkAccessManager* networkManager,
                            QObject* parent = nullptr);

    /// Test seam: replies come from the injected factory only, so a transfer can
    /// run without a network. Mirrors DownloadQueue's two-constructor split.
    SunoDownloader(SunoDatabase& db, AudioEngine* audioEngine, ReplyFactory replyFactory);
    ~SunoDownloader() override;

    /// Save a clip to disk. Returns an error only for the fail-closed decisions
    /// made before any byte moves; a transfer that later fails is reported
    /// through downloadStateChanged.
    [[nodiscard]] std::expected<DownloadStarted, QString>
    download(const SunoClip& clip, DownloadAction action = DownloadAction::SaveOnly);

    /// Save (reusing an already-downloaded file) then play. Its own entry point
    /// because SunoController and the single-clip "play" gesture mean exactly
    /// this.
    void downloadAndPlay(const SunoClip& clip);

    /// Abort a live transfer and drop its queued work. The queue removes the
    /// .part file, so nothing partial is visible at the destination and no
    /// saved-file notification is emitted.
    [[nodiscard]] bool cancelDownload(const std::string& clipId);

    [[nodiscard]] static bool isSupportedMediaUrl(const QString& url);

    /// Injects how an encrypted body's content key is obtained. Production wires
    /// the client (owner of the bearer the rights server wraps the key with); a
    /// test supplies its own. No effect on a download already started.
    void setContentKeyFetcher(ContentKeyFetcher fetcher) {
        contentKeyFetcher_ = std::move(fetcher);
    }
    /// The URL of a media form this client can fetch, encrypted or not.
    [[nodiscard]] static std::optional<std::string>
    selectDownloadUrl(const SunoClip& clip, vc::SunoDownloadFormat format);

    /// The server's own answer to "may this account SAVE this clip", as one
    /// sentence, or nullopt when no lock was raised. Reported, never enforced:
    /// vetoing the transfer refused 36 of 40 captured clips (see the .cpp).
    [[nodiscard]] static std::optional<QString> downloadProductLock(const SunoClip& clip);
    /// The media form to fetch, with the extension it is written under and
    /// whether its body needs decrypting first.
    [[nodiscard]] static std::optional<MediaSelection>
    selectMedia(const SunoClip& clip, vc::SunoDownloadFormat format);
    void saveLyricsSidecar(const std::string& clipId,
                           const std::string& json,
                           const QJsonDocument& doc,
                           const std::vector<SunoClip>& clips);
    // T0037: both are static and take their paths as arguments so the finalize
    // job is a pure function of captured values. A worker closure needing `this`
    // -- or a QPointer read from the worker, its own race -- would reintroduce the
    // T0032 use-after-free inside a thread-safe-looking refactor.
    static void saveMetadataSidecar(fs::path audioPath, const SunoClip& clip);

    // Embedded tagging functionality
    static void tagAudioFile(const fs::path& path, const SunoClip& clip);

    /// The `SUNO_ID` embedded in a saved file, or nullopt (T0169). A private
    /// static rather than a file-local helper so resolveDestPath sees one symbol:
    /// this file carries two overlapping anonymous namespaces, and a file-local
    /// helper defined after first use is how an unknown-symbol link error arrives.
    [[nodiscard]] static std::optional<std::string> embeddedSunoId(const fs::path& path);

signals:
    /// T0037: emitted from finalizeThread_ once tags and sidecars are written, so
    /// the GUI thread runs addAndPlay and fileSaved. A signal with `this` as
    /// context rather than QMetaObject::invokeMethod because Qt discards a queued
    /// delivery whose receiver is destroyed.
    void finalizeFinished(const QString& clipId, const QString& destPath, bool play);
    /// Forwarded from the DownloadQueue for controller/bridge progress wiring.
    void downloadStateChanged(const QString& clipId, int state, int progressPercent);
    void downloadQueueIdle();
    /// The file is on disk with its tags and sidecars written. Emitted for every
    /// completed transfer and for an already-present file, regardless of action:
    /// the per-clip result channel, so a batch needs no aggregate status string.
    void fileSaved(const QString& clipId, const QString& path);
    void playbackReady(const QString& clipId);
    /// A finished transfer that could not become a playable file: a license that
    /// would not authenticate, or a body that would not decrypt. Emitted from the
    /// finalize worker, so the handler is queued.
    void finalizeFailed(const QString& clipId, const QString& reason);

private:
    SunoDatabase& db_;
    AudioEngine* audioEngine_;
    std::unique_ptr<DownloadQueue> queue_;

    /// The client that answers the content-rights call. Null in the test
    /// constructor, which supplies its own key provider.
    SunoClient* client_{nullptr};
    /// How a content key is obtained. Injected so the encrypted path can be
    /// driven without a network.
    ContentKeyFetcher contentKeyFetcher_;

    /// T0037: finalize work (TagLib tagging + two sidecar writes) blocks, and ran
    /// on the GUI thread from handleItemState, freezing the UI for every completed
    /// download. One worker thread, not one per download: TagLib writes the same
    /// file and the sidecars sit beside it, so concurrent finalizers would race on
    /// the path they all just resolved.
    ///
    /// Jobs are `std::function` because the payload closes over an already-copied
    /// PendingDownload — the closure captures by value, so it cannot outlive the
    /// clip it describes.
    QThread finalizeThread_;

    /// Runs `job` on finalizeThread_. Ignored while `this` is being destroyed,
    /// which is why the destructor stops the thread before members go.
    void runFinalize(std::function<void()> job);

    struct PendingDownload {
        SunoClip clip;
        fs::path destPath;
        DownloadAction action{DownloadAction::SaveOnly};
        /// The body on disk is encrypted and needs a content key before it is
        /// audio. The decrypt runs in the finalize worker, after the key arrives.
        bool encrypted{false};
    };

    /// Clip payloads awaiting their queue completion hook, keyed by clip id.
    std::unordered_map<std::string, PendingDownload> pendingClips_;

    /// A content key the server granted, and when it arrived.
    ///
    /// Mirrors the site's license client: one key per clip cached for an hour
    /// (`CONTENT_KEY_CACHE_TIME = 3600000`) and marked cache-vs-network. The
    /// wrapped license is bound to the requesting token but the key inside is the
    /// CLIP's, so a cached one survives a bearer refresh and a different session.
    ///
    /// This is also what keeps a batch or replay from spending one
    /// `/api/mango/rights` call per play — that route is the site's playback
    /// licence path, rate-limited to one request per second, and an uncached fetch
    /// per play is the one way this client could look like a scraper.
    struct CachedContentKey {
        ContentKey key;
        std::chrono::steady_clock::time_point fetchedAt;
    };
    std::unordered_map<std::string, CachedContentKey> contentKeys_;
    /// One hour, exactly the site's own window.
    static constexpr std::chrono::seconds kContentKeyTtl{3600};

    /// Destination handed to each clip, sticky for this process so the transfer,
    /// the tagger and both sidecar writers agree on one path. destOwner_ breaks
    /// title ties.
    std::unordered_map<std::string, fs::path> destByClip_;
    std::unordered_map<std::string, std::string> destOwner_;

    /// Sanitize a title and fall back to the clip id when the result is empty.
    [[nodiscard]] static std::string safeStem(std::string_view title, const std::string& clipId);

    void wireQueue();
    /// T0037/T0200: the finalize thread and its queued completion. Called by BOTH
    /// constructors — a production downloader without it emits into nothing.
    void wireFinalize();
    void enqueueAudio(const SunoClip& clip, const MediaSelection& media, DownloadAction action);
    void handleItemState(const std::string& clipId, DownloadState state);
    /// Asks for the content key of an encrypted body and finishes the download
    /// when it arrives. Runs on the GUI thread; the decrypt is queued to the
    /// finalize worker. A key within kContentKeyTtl is reused, not re-requested.
    void fetchContentKey(const std::string& clipId, const PendingDownload& pending, bool play);
    /// The half of fetchContentKey that runs once there is a usable key: the
    /// decrypt on the finalize worker, then the tags and the completion.
    void finishEncryptedDownload(PendingDownload pending, bool play, ContentKey key);
    [[nodiscard]] std::expected<DownloadStarted, QString>
    finishAlreadyOnDisk(const SunoClip& clip, const fs::path& path, DownloadAction action);
    bool addAndPlay(const fs::path& path, const std::string& clipId);

    /// Destination for a clip, claimed on first use. No filesystem probe, so it
    /// answers the same before and after the bytes land (see the .cpp).
    [[nodiscard]] fs::path resolveDestPath(const SunoClip& clip, const std::string& extension);
    /// Where a clip is, or would be, saved. Claims nothing: used by the sidecar
    /// writers, which run for clips this downloader never fetched.
    [[nodiscard]] fs::path defaultDestPathFor(const std::string& clipId) const;
    [[nodiscard]] static QString noUsableMediaMessage(const SunoClip& clip);

    [[nodiscard]] fs::path getDownloadDir() const;
};

} // namespace vc::suno
