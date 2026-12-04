#include "suno/SunoDownloader.hpp"

#include <QFile>
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "suno/CapturedHosts.hpp"
#include "suno/ClipResolver.hpp"
#include "suno/MangoCrypto.hpp"
#include "suno/SunoLyrics.hpp"
#include "util/FileUtils.hpp"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QUrl>
#include <format>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <ranges>
#include <utility>

// TagLib Includes
#include <taglib/mp4file.h>
#include <taglib/mpegfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/fileref.h>
#include <taglib/unsynchronizedlyricsframe.h>
#include <taglib/synchronizedlyricsframe.h>
#include <taglib/textidentificationframe.h>
#include <taglib/flacfile.h>
#include <taglib/xiphcomment.h>

namespace vc::suno {

namespace {

/// The extension of the unencrypted form this client fetches. A WAV request
/// is rejected before a destination is ever chosen (see download()).
constexpr std::string_view kAudioExtension = ".mp3";

/// The extension a media form is written under, or nullopt when this client will
/// not fetch the form. Names follow the CONTENT, not the wire type: an
/// `m4a-opus` body is an MP4 container with Opus in it.
std::optional<std::string> extensionFor(const std::string& contentType, const bool encrypted) {
    if (encrypted) {
        if (contentType == "m4a-opus") {
            return std::string(".m4a");
        }
        if (contentType == "webm-opus") {
            return std::string(".webm");
        }
        // An encrypted form this client cannot name is one it will not fetch:
        // the guess would end up in a filename.
        return std::nullopt;
    }
    if (contentType == "mp3") {
        return std::string(".mp3");
    }
    return std::nullopt;
}

} // namespace

SunoDownloader::SunoDownloader(SunoClient* client,
                               SunoDatabase& db,
                               AudioEngine* audioEngine,
                               QNetworkAccessManager* networkManager,
                               QObject* parent)
    : QObject(parent),
      db_(db),
      audioEngine_(audioEngine),
      // The queue adopts the controller-provided manager; this is the one
      // QNetworkAccessManager for clip downloads (no ad-hoc managers here).
      queue_(std::make_unique<DownloadQueue>(networkManager, this)),
      client_(client) {
    // The content-rights call turns an encrypted body into audio; it lives on
    // the client, which owns the bearer the rights server wraps the key with.
    if (client_) {
        contentKeyFetcher_ = [client](const std::string& clipId,
                                      std::function<void(std::expected<ContentKey, QString>)> done) {
            client->requestContentKey(clipId, std::move(done));
        };
    }
    // T0200: finalize wiring is NOT test-only. In the ReplyFactory constructor
    // only, the shipped downloader emitted into nothing: no tags, sidecars,
    // fileSaved or auto-play.
    wireFinalize();
    wireQueue();
}

SunoDownloader::SunoDownloader(SunoDatabase& db,
                               AudioEngine* audioEngine,
                               ReplyFactory replyFactory)
    : QObject(nullptr),
      db_(db),
      audioEngine_(audioEngine),
      queue_(std::make_unique<DownloadQueue>(std::move(replyFactory), this)) {
    wireFinalize();
    wireQueue();
}

SunoDownloader::~SunoDownloader() {
    // T0037: stop the finalize thread BEFORE anything it touches goes away.
    // quit() drains nothing, so wait() lets a running job finish: returning
    // mid-write would leave TagLib writing a file this destructor invalidates
    // (the T0032 use-after-free, reached the other way round). The unbounded
    // wait is correct because a TagLib write is short. A job still QUEUED when
    // quit() lands never runs — acceptable on shutdown, but the clip stays
    // untagged with no fileSaved.
    finalizeThread_.quit();
    finalizeThread_.wait();
}

void SunoDownloader::wireFinalize() {
    // T0037: queued, so the handler runs on the GUI thread where addAndPlay and
    // the QML signals belong, and Qt drops the delivery if `this` is gone.
    connect(this, &SunoDownloader::finalizeFinished, this,
            [this](const QString& clipId, const QString& destPath, bool play) {
                if (play) {
                    static_cast<void>(addAndPlay(fs::path(destPath.toStdString()),
                                                 clipId.toStdString()));
                }
                emit fileSaved(clipId, destPath);
            },
            Qt::QueuedConnection);
    connect(this, &SunoDownloader::finalizeFailed, this,
            [this](const QString& clipId, const QString& reason) {
                LOG_ERROR("SunoDownloader: a clip could not be finished: {}",
                          reason.toStdString());
                emit downloadStateChanged(clipId,
                                          static_cast<int>(DownloadState::FailedPermanent), 0);
            },
            Qt::QueuedConnection);
    finalizeThread_.setObjectName(QStringLiteral("SunoDownloader::finalize"));
    finalizeThread_.start();
}

void SunoDownloader::runFinalize(std::function<void()> job) {
    // Captured by value so the closure cannot reference a dead SunoDownloader.
    QMetaObject::invokeMethod(
            &finalizeThread_, [work = std::move(job)]() { work(); },
            Qt::QueuedConnection);
}

void SunoDownloader::wireQueue() {
    connect(queue_.get(), &DownloadQueue::itemStateChanged, this,
            [this](const QString& clipId, int state, int progressPercent) {
                emit downloadStateChanged(clipId, state, progressPercent);
                handleItemState(clipId.toStdString(),
                                static_cast<DownloadState>(state));
            });
    connect(queue_.get(), &DownloadQueue::queueIdle,
            this, &SunoDownloader::downloadQueueIdle);
}

fs::path SunoDownloader::getDownloadDir() const {
  fs::path dir = CONFIG.suno().downloadPath;
  if (dir.empty()) {
    QString musicLoc = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (musicLoc.isEmpty()) musicLoc = QDir::homePath() + "/Music";
    dir = fs::path(musicLoc.toStdString());
  }
  if (auto result = vc::file::ensureDir(dir); !result) {
    LOG_WARN("SunoDownloader: Failed to create download directory: {}",
             result.error().message);
  }
  return dir;
}

std::string SunoDownloader::safeStem(std::string_view title, const std::string& clipId) {
  std::string safe = vc::file::sanitizeFilename(std::string(title));
  return safe.empty() ? clipId : safe;
}

namespace {

bool isUsableCapturedUrl(const std::string& value) {
    if (value.empty()) return false;

    const QString text = QString::fromStdString(value);
    if (text.contains(QStringLiteral("/api/forbidden"), Qt::CaseInsensitive)) {
        return false;
    }

    const QUrl url(text);
    // T0033: the scheme/port/userinfo/path half is the registry's via
    // mayBeFetched (a media download carries no bearer). The host test stays and
    // is not redundant: the registry admits every captured host — artwork, Clerk,
    // studio API — while this asks the narrower "is this the audio delivery
    // host". The `api/forbidden` sentinel is likewise endpoint identity, not host
    // policy. Media hosts come from the registry, both the streaming origin and
    // the progressive CloudFront distribution: the old literal covered only the
    // streaming origin, which refused the encrypted progressive form — the one
    // every synced clip carries — before it was ever fetched.
    bool mediaHost = false;
    for (const auto role : {hosts::Role::MediaOrigin, hosts::Role::CloudFront}) {
        for (const auto& rule : hosts::hostsForRole(role)) {
            if (url.host().compare(QString::fromUtf8(rule.host.data(), static_cast<qsizetype>(rule.host.size())),
                                   Qt::CaseInsensitive) == 0) {
                mediaHost = true;
                break;
            }
        }
        if (mediaHost) {
            break;
        }
    }
    if (!mediaHost) {
        return false;
    }
    // A fragment is refused here rather than in the registry: it is not sent to
    // the server, so it is not a host fact, and `test_ClipParser.cpp:220` pins the
    // refusal. mayBeFetched deliberately ignores it — a fragment-less host is
    // still reachable, and the registry should not arbitrate fragment policies.
    if (!url.fragment().isEmpty()) {
        return false;
    }
    if (!hosts::mayBeFetched(url, hosts::Tier::Production)) {
        return false;
    }

    return !url.path().contains(QStringLiteral("api/forbidden"),
                                Qt::CaseInsensitive);
}

} // namespace

/// The server's own answer to "may this account SAVE this clip" — reported, and
/// deliberately NOT a veto.
///
/// It was a veto, and it is why nothing ever played: 36 of 40 captured clips
/// carry `is_download_unlocked: false`, so the gate refused the whole library
/// before a byte was fetched. It existed to avoid spending a transfer on an
/// unplayable body — the captured form is ciphertext (`m4a-opus`, no `ftyp`) and
/// the old `content_type == "mp3"` filter rejected 100% of observed media — so
/// the flag was read as "the server said no". Two facts changed that:
///
///  * The body is decryptable: `POST /api/mango/rights` returns a content key
///    wrapped under SHA-256 of the request's own token, and the body is one
///    AES-128-CTR stream under it (MangoLicense.hpp / MangoCrypto.hpp) — verified
///    live, and the site's own script does exactly this.
///  * The flag governs the server's download PRODUCT, not the media. The site
///    gates its "Download" button on it and prepares files through another route
///    family (`/api/download/clip/`, `/api/download/clips/zip/prepare`) that this
///    client never calls: it fetches the same unsigned progressive asset the
///    account already streams.
///
/// So the flag is recorded, not enforced. What still refuses is the server: a 403
/// from the media host or a 401 from the rights route, reported to the user.
/// Deliberately not asserted: a download quota. That is `[LEAD]`-grade
/// third-party material, not this client's explanation.
std::optional<QString> SunoDownloader::downloadProductLock(const SunoClip& clip) {
    if (clip.is_download_unlocked.value_or(true)) {
        return std::nullopt;
    }
    if (!clip.download_disabled_reason.empty()) {
        return QStringLiteral("Suno locks this clip in its download product (%1).")
            .arg(QString::fromStdString(clip.download_disabled_reason));
    }
    return QStringLiteral("Suno locks this clip in its download product.");
}

bool SunoDownloader::isSupportedMediaUrl(const QString& url)
{
    return isUsableCapturedUrl(url.toStdString());
}

std::optional<MediaSelection>
SunoDownloader::selectMedia(const SunoClip& clip, const vc::SunoDownloadFormat format) {
    if (format != vc::SunoDownloadFormat::MP3 || clip.status != "complete") {
        return std::nullopt;
    }

    // Encrypted form first, as the site's own player does: the progressive entry
    // is what every synced clip carries; plain mp3 is the older capture's.
    std::optional<MediaSelection> plain;
    for (const auto& media : clip.media_urls) {
        if (!isUsableCapturedUrl(media.url)) {
            continue;
        }
        // `encoding` marks the encrypted variant — the site makes the same test.
        const bool encrypted = !media.encoding.empty();
        const auto extension = extensionFor(media.content_type, encrypted);
        if (!extension) {
            continue;
        }
        if (encrypted) {
            return MediaSelection{media.url, *extension, true};
        }
        if (!plain) {
            plain = MediaSelection{media.url, *extension, false};
        }
    }

    return plain;
}

std::optional<std::string>
SunoDownloader::selectDownloadUrl(const SunoClip& clip,
                                  const vc::SunoDownloadFormat format) {
    const auto media = selectMedia(clip, format);
    if (!media) {
        return std::nullopt;
    }
    return media->url;
}

// Restates the fail-closed decision selectDownloadUrl() already made, so a dead
// button is an explained one. Says nothing about which media types exist or
// which host is used: the mp3-only predicate is an internal filter, logged rather
// than shown. Reached after the local gates passed, so the remaining causes are
// local: the clip is unfinished, or its media is not a form this client fetches.
QString SunoDownloader::noUsableMediaMessage(const SunoClip& clip) {
    if (clip.status != "complete") {
        return QStringLiteral("This clip is not finished (status: %1), so there is no audio to "
                              "save yet.")
            .arg(clip.status.empty() ? QStringLiteral("unknown")
                                     : QString::fromStdString(clip.status));
    }
    return QStringLiteral(
        "This clip's audio is served in a format or from a host this client "
        "will not fetch, so there is nothing to save.");
}

std::expected<DownloadStarted, QString> SunoDownloader::download(const SunoClip& clip,
                                                                const DownloadAction action) {
    if (clip.id.empty()) {
        return std::unexpected(
            QStringLiteral("This clip has no identifier, so it cannot be saved."));
    }

    // A play request is not a format request. `downloadFormat` is a SAVE
    // preference; applying it here made `SaveAndPlay` refuse with a WAV setting,
    // silently, because downloadAndPlay() discards the error. Playback always
    // fetches the progressive stream — the only form this client can decrypt.
    // SaveOnly keeps the preference and the refusal.
    const auto saveFormat = CONFIG.suno().downloadFormat;
    const auto format = action == DownloadAction::SaveAndPlay ? vc::SunoDownloadFormat::MP3
                                                             : saveFormat;
    if (format != vc::SunoDownloadFormat::MP3) {
        LOG_WARN("SunoDownloader: WAV download rejected: conversion route is LEAD-only");
        return std::unexpected(
            QStringLiteral("WAV download is unavailable: the conversion route is not "
                           "capture-backed."));
    }

    // The download-product lock is RECORDED, not enforced: as a veto it refused
    // the entire captured library (36 of 40 clips are locked) before a byte was
    // fetched. See downloadProductLock() for why the old reasoning expired.
    if (const auto lock = downloadProductLock(clip)) {
        LOG_INFO("SunoDownloader: clip is locked in Suno's download product ({}); fetching the "
                 "streamed media the account can already play",
                 lock->toStdString());
    }

    const auto media = selectMedia(clip, format);
    if (!media) {
        LOG_WARN("SunoDownloader: no usable captured media URL (status {})",
                 clip.status);
        return std::unexpected(noUsableMediaMessage(clip));
    }

    const fs::path targetPath = resolveDestPath(clip, media->extension);
    if (fs::exists(targetPath)) {
        return finishAlreadyOnDisk(clip, targetPath, action);
    }

    enqueueAudio(clip, *media, action);
    return DownloadStarted{clip.id, action, false};
}

void SunoDownloader::downloadAndPlay(const SunoClip& clip) {
    static_cast<void>(download(clip, DownloadAction::SaveAndPlay));
}

bool SunoDownloader::cancelDownload(const std::string& clipId) {
    if (clipId.empty()) {
        return false;
    }
    // The queue drops the .part file and emits the terminal Cancelled state,
    // which is what clears pendingClips_; nothing is written to disk and no
    // saved-file notification is emitted.
    return queue_->cancel(clipId);
}

std::expected<DownloadStarted, QString>
SunoDownloader::finishAlreadyOnDisk(const SunoClip& clip,
                                    const fs::path& path,
                                    const DownloadAction action) {
    if (action == DownloadAction::SaveAndPlay) {
        // Pre-existing shortcut, preserved deliberately: a clip already in the
        // download directory goes straight to the transport with no transfer,
        // and the synthetic Completed state is emitted only when playback
        // actually started.
        if (addAndPlay(path, clip.id)) {
            emit downloadStateChanged(QString::fromStdString(clip.id),
                                      static_cast<int>(DownloadState::Completed), 100);
        } else {
            LOG_WARN("SunoDownloader: a clip is on disk but could not be enqueued for playback");
        }
        return DownloadStarted{clip.id, action, true};
    }

    // SaveOnly: the file is already where it belongs, so announce it and
    // leave the playlist and the transport exactly as they were.
    emit fileSaved(QString::fromStdString(clip.id), QString::fromStdString(path.string()));
    emit downloadStateChanged(QString::fromStdString(clip.id),
                              static_cast<int>(DownloadState::Completed), 100);
    return DownloadStarted{clip.id, action, true};
}

fs::path SunoDownloader::resolveDestPath(const SunoClip& clip, const std::string& extension) {
    if (const auto known = destByClip_.find(clip.id); known != destByClip_.end()) {
        return known->second;
    }

    const fs::path dir = getDownloadDir();
    const std::string stem = safeStem(clip.title, clip.id);
    fs::path candidate = dir / (stem + extension);

    // Two clips sharing a title must not share a file, or a batch silently
    // overwrites the first with the second: the plain name counts as taken once
    // another clip holds it, and the clip id breaks the tie. Deliberately NOT
    // keyed on fs::exists() — a file from an earlier session must still be
    // reused, and probing here would make the path depend on whether our own
    // bytes had landed, so the transfer and the sidecar writers could disagree.
    //
    // The key is lowercased because APFS and NTFS compare case-insensitively:
    // `Song.mp3` and `song.mp3` are one file but two keys here, and the second
    // clip would clobber the first. That comparison belongs to the filesystem,
    // not to sanitizeFilename.
    const auto claim = [](const fs::path& path) {
        std::string key = path.string();
        std::ranges::transform(key, key.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return key;
    };

    // T0169: the stale-file half of the tie-break. `destOwner_` only knows paths
    // THIS process handed out, so a plain-named file from an EARLIER session is
    // invisible and a matching title silently overwrites it — data loss with no
    // error anywhere. Reading the embedded SUNO_ID closes it without renaming:
    // the "already downloaded" shortcut still works for the real owner, and a
    // foreign file stops counting as taken-by-us. Only a FOREIGN match may move
    // `candidate`; ours never may, because that would make the path depend on
    // transfer timing.
    if (!destOwner_.contains(claim(candidate))) {
        if (const auto embedded = embeddedSunoId(candidate); embedded && *embedded != clip.id) {
            // Someone else's file: fall through to the id-suffixed name.
            destOwner_.emplace(claim(candidate), *embedded);
            candidate = dir / (stem + "-" + vc::file::sanitizeFilename(clip.id) + extension);
        } else if (embedded) {
            // Our own file from a previous session: reuse the plain name.
            // Deliberately does NOT claim `destOwner_`: recording ourselves would
            // make the block below see the name as taken and rename it, losing
            // the reuse this clip is entitled to.
            candidate = dir / (stem + extension);
        }
    }
    if (destOwner_.contains(claim(candidate))) {
        // clip.id is sanitized because it lands in a path and ClipParser only
        // validates non-emptiness: an id containing "../" would write outside the
        // download directory.
        candidate = dir / (stem + "-" + vc::file::sanitizeFilename(clip.id) + extension);
    }
    destOwner_.emplace(claim(candidate), clip.id);
    destByClip_.emplace(clip.id, candidate);
    return candidate;
}

fs::path SunoDownloader::defaultDestPathFor(const std::string& clipId) const {
    if (const auto known = destByClip_.find(clipId); known != destByClip_.end()) {
        return known->second;
    }
    // Claims nothing: a lyrics fetch can arrive for a clip this downloader never
    // saved, and must not steal a destination from a pending download.
    const auto clip = resolveClip({}, db_, clipId);
    // The same extension the transfer would use, so the sidecar a lyrics
    // fetch writes lands beside the file it belongs to.
    std::string extension(kAudioExtension);
    if (clip) {
        if (const auto media = selectMedia(*clip, CONFIG.suno().downloadFormat)) {
            extension = media->extension;
        }
    }
    return getDownloadDir() / (safeStem(clip ? clip->title : std::string{}, clipId) + extension);
}

/// Route one transfer through the shared DownloadQueue; tagging/sidecars run
/// from the completion hook in handleItemState().
void SunoDownloader::enqueueAudio(const SunoClip& clip,
                                  const MediaSelection& media,
                                  const DownloadAction action) {
    if (const auto live = pendingClips_.find(clip.id); live != pendingClips_.end()) {
        // A live job owns this clip id and DownloadQueue rejects a second. The
        // old branch overwrote and then erased the live completion record, so the
        // transfer finished untagged and unannounced. Escalate instead:
        // SaveAndPlay wins, the only direction a later request may move it.
        if (action == DownloadAction::SaveAndPlay) {
            live->second.action = DownloadAction::SaveAndPlay;
        }
        return;
    }

    const fs::path targetPath = resolveDestPath(clip, media.extension);
    pendingClips_.emplace(clip.id, PendingDownload{clip, targetPath, action, media.encrypted});
    if (!queue_->enqueue(clip.id, media.url, targetPath)) {
        pendingClips_.erase(clip.id);  // rejected for a reason only the queue knows
    }
}

void SunoDownloader::handleItemState(const std::string& clipId, DownloadState state) {
    if (!isTerminal(state)) return;

    const auto it = pendingClips_.find(clipId);
    if (it == pendingClips_.end()) return;
    const PendingDownload pending = it->second;
    pendingClips_.erase(it);

    switch (state) {
        case DownloadState::Completed: {
            // T0037: tagging and both sidecar writes moved off the GUI thread.
            // They are blocking I/O (TagLib rewrites the ID3 container) and run
            // once per completed download, so a batch froze the UI per clip.
            // `pending` is copied into the closure, so the worker never reads
            // pendingClips_ while the next completion mutates it. addAndPlay stays
            // in the completion half so the file, tags and sidecars are all in
            // place before the path reaches the audio engine.
            const bool play = pending.action == DownloadAction::SaveAndPlay;
            const QString clipIdQt = QString::fromStdString(clipId);
            const fs::path destPath = pending.destPath;

            // An encrypted body is ciphertext until the content key arrives; the
            // key comes from the server, so finishing continues in the callback.
            if (pending.encrypted) {
                fetchContentKey(clipId, pending, play);
                break;
            }
            // The closure captures `this`, safe HERE ONLY because the destructor
            // quits and joins finalizeThread_ before any member dies: a job either
            // runs while the object is whole or is discarded with the event loop.
            // Do not move it anywhere that outlives the join — a queued lambda on
            // a destroyed object is the T0032 bug, and a QPointer guard cannot fix
            // it because reading the QPointer from the worker races the death it
            // is meant to observe. tagAudioFile/saveMetadataSidecar are static and
            // take the resolved path so this touches no mutable member:
            // destByClip_/destOwner_ are GUI-thread state and a second, quieter race.
            runFinalize([this, pending, clipIdQt, destPath, play]() {
                tagAudioFile(pending.destPath, pending.clip);
                saveMetadataSidecar(destPath, pending.clip);
                emit finalizeFinished(clipIdQt, QString::fromStdString(destPath.string()), play);
            });
            break;
        }
        case DownloadState::FailedPermanent:
            LOG_ERROR("SunoDownloader: permanent failure for a clip");
            break;
        case DownloadState::FailedRetryable:
            LOG_WARN("SunoDownloader: retries exhausted for a clip");
            break;
        default:
            break;  // Cancelled needs no post-processing
    }
}

namespace {

/// Decrypts an encrypted media body in place: one AES-128-CTR stream, chunk at a
/// time into a sibling file, swapped in only when complete. A crash leaves either
/// the encrypted body or the decrypted one, never half of each.
bool decryptMediaBody(const fs::path& path, const ContentKey& key) {
    std::error_code ec;
    std::unique_ptr<CtrStream> stream;
    {
        CtrStream candidate(key.key, key.counter);
        if (!candidate.valid()) {
            LOG_ERROR("SunoDownloader: the content key is not usable");
            return false;
        }
        stream = std::make_unique<CtrStream>(std::move(candidate));
    }

    const fs::path target = path.string() + ".decrypting";
    // The read/write pass is its own scope so the swap happens only after BOTH
    // handles close: Windows refuses to remove or rename a file with an open
    // handle, so swapping while `source` was open failed every encrypted download
    // with "Access is denied" there while passing on POSIX. The encrypted-body
    // test is the regression guard.
    {
        QFile source(QString::fromStdString(path.string()));
        if (!source.open(QIODevice::ReadOnly)) {
            LOG_ERROR("SunoDownloader: cannot read the encrypted file to decrypt it");
            return false;
        }

        QFile output(QString::fromStdString(target.string()));
        if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            LOG_ERROR("SunoDownloader: cannot write the decrypted file");
            return false;
        }
        constexpr qint64 kChunk = 64 * 1024;
        QByteArray head;
        while (true) {
            const QByteArray chunk = source.read(kChunk);
            if (chunk.isEmpty()) {
                break;
            }
            const QByteArray clear = stream->process(chunk);
            if (head.isEmpty()) {
                head = clear.left(12);
            }
            if (!clear.isEmpty() && output.write(clear) != clear.size()) {
                LOG_ERROR("SunoDownloader: writing the decrypted file failed");
                output.close();
                std::filesystem::remove(target, ec);
                return false;
            }
        }
        // Container check: a wrong key or corrupt body decrypts to non-container
        // bytes, and an .m4a no player can open explains nothing. The two magics
        // are the media forms': ISO base media ("ftyp" at offset 4) and EBML/WebM.
        const bool mp4 = head.size() >= 8 && head.mid(4, 4) == QByteArrayLiteral("ftyp");
        const bool webm = head.size() >= 4 && head.left(4) == QByteArrayLiteral("\x1a\x45\xdf\xa3");
        if (!mp4 && !webm) {
            LOG_ERROR("SunoDownloader: the decrypted body is not an audio container");
            output.close();
            std::filesystem::remove(target, ec);
            return false;
        }
        const QByteArray tail = stream->finish();
        if (!tail.isEmpty() && output.write(tail) != tail.size()) {
            LOG_ERROR("SunoDownloader: writing the decrypted file failed");
            output.close();
            std::filesystem::remove(target, ec);
            return false;
        }
    }

    // Swap in the decrypted file. The target is ours and the replacement is
    // complete, so removing it first cannot lose anything: worst case the body
    // stays encrypted.
    std::filesystem::remove(path, ec);
    ec.clear();
    std::filesystem::rename(target, path, ec);
    if (ec) {
        LOG_ERROR("SunoDownloader: cannot replace the file with the decrypted body: {}",
                  ec.message());
        std::filesystem::remove(target, ec);
        return false;
    }
    return true;
}

} // namespace

void SunoDownloader::fetchContentKey(const std::string& clipId,
                                    const PendingDownload& pending,
                                    const bool play) {
    // A key granted under an hour ago is reused. Both reasons are measured: the
    // site's own license client caches one key per clip for
    // CONTENT_KEY_CACHE_TIME = 3 600 000 ms, and this client paces authenticated
    // requests at one per second, so a batch of N clips already issues N licence
    // calls. The key belongs to the CLIP, not the session — the licence is wrapped
    // under a token but the media key that comes out survives a bearer refresh.
    if (const auto cached = contentKeys_.find(clipId); cached != contentKeys_.end()) {
        if (std::chrono::steady_clock::now() - cached->second.fetchedAt < kContentKeyTtl) {
            LOG_INFO("SunoDownloader: reusing a cached content key (under an hour old)");
            finishEncryptedDownload(pending, play, cached->second.key);
            return;
        }
        contentKeys_.erase(cached);
    }

    if (!contentKeyFetcher_) {
        LOG_ERROR("SunoDownloader: clip has an encrypted body and this build has no way to "
                  "ask for its key");
        emit finalizeFailed(QString::fromStdString(clipId),
                            QStringLiteral("This build cannot unlock encrypted playback."));
        return;
    }

    contentKeyFetcher_(clipId, [this, clipId, pending, play](
                                   std::expected<ContentKey, QString> key) {
        if (!key) {
            LOG_ERROR("SunoDownloader: no content key for clip: {}",
                      key.error().toStdString());
            emit finalizeFailed(QString::fromStdString(pending.clip.id), key.error());
            return;
        }
        // Only a key that authenticated is cached: a refusal must not shadow a
        // later attempt, and there is nothing to store.
        contentKeys_.insert_or_assign(
                clipId, CachedContentKey{*key, std::chrono::steady_clock::now()});
        finishEncryptedDownload(pending, play, *key);
    });
}

void SunoDownloader::finishEncryptedDownload(PendingDownload pending,
                                             const bool play,
                                             ContentKey key) {
    runFinalize([this, pending, play, key = std::move(key)]() {
        if (!decryptMediaBody(pending.destPath, key)) {
            emit finalizeFailed(QString::fromStdString(pending.clip.id),
                                QStringLiteral("The downloaded audio could not be decrypted."));
            return;
        }
        tagAudioFile(pending.destPath, pending.clip);
        saveMetadataSidecar(pending.destPath, pending.clip);
        emit finalizeFinished(QString::fromStdString(pending.clip.id),
                              QString::fromStdString(pending.destPath.string()), play);
    });
}

void SunoDownloader::tagAudioFile(const fs::path& path, const SunoClip& clip) {
    LOG_INFO("SunoDownloader: Tagging file");

    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".mp3") {
        TagLib::MPEG::File f(path.c_str());
        // TagLib returns a null tag when the file will not open, and a rename on
        // HTTP 200 does not guarantee a readable MPEG stream: every write below
        // would go through that null pointer.
        if (!f.isValid()) {
            LOG_WARN("SunoDownloader: a file is not a readable MPEG file; left untagged");
            return;
        }
        TagLib::ID3v2::Tag* tag = f.ID3v2Tag(true);
        if (!tag) {
            LOG_WARN("SunoDownloader: no ID3v2 tag available");
            return;
        }

        tag->setTitle(TagLib::String(clip.title, TagLib::String::UTF8));
        tag->setArtist(TagLib::String(clip.display_name, TagLib::String::UTF8));
        tag->setAlbum(TagLib::String("Suno AI Generations", TagLib::String::UTF8));
        tag->setComment(TagLib::String(clip.id, TagLib::String::UTF8));

        // Unsynced Lyrics
        if (!clip.metadata.lyrics.empty()) {
            tag->removeFrames("USLT");
            auto* frame = new TagLib::ID3v2::UnsynchronizedLyricsFrame();
            frame->setText(TagLib::String(clip.metadata.lyrics, TagLib::String::UTF8));
            frame->setLanguage("eng");
            tag->addFrame(frame);
        }

        // Custom Suno Metadata
        auto addTxxx = [&](const std::string& desc, const std::string& val) {
            auto* frame = new TagLib::ID3v2::UserTextIdentificationFrame();
            frame->setDescription(TagLib::String(desc, TagLib::String::UTF8));
            frame->setText(TagLib::String(val, TagLib::String::UTF8));
            tag->addFrame(frame);
        };

        addTxxx("SUNO_ID", clip.id);
        addTxxx("SUNO_PROMPT", clip.metadata.prompt);
        addTxxx("SUNO_STYLE", clip.metadata.tags);
        addTxxx("SUNO_MODEL", clip.model_name);

        f.save();
    } else if (ext == ".m4a" || ext == ".mp4") {
        TagLib::MP4::File f(path.c_str());
        if (!f.isValid()) {
            LOG_WARN("SunoDownloader: a file is not a readable MP4 file; left untagged");
            return;
        }
        TagLib::MP4::Tag* tag = f.tag();
        if (!tag) {
            LOG_WARN("SunoDownloader: no MP4 tag available");
            return;
        }

        tag->setTitle(TagLib::String(clip.title, TagLib::String::UTF8));
        tag->setArtist(TagLib::String(clip.display_name, TagLib::String::UTF8));
        tag->setAlbum(TagLib::String("Suno AI Generations", TagLib::String::UTF8));
        tag->setComment(TagLib::String(clip.id, TagLib::String::UTF8));

        // Same metadata as the MP3 branch, as freeform atoms.
        // "----:mean:name" is the key shape a player reads back.
        const auto setCustom = [&](const char* name, const std::string& value) {
            tag->setItem(TagLib::String(std::string("----:com.apple.iTunes:") + name),
                         TagLib::MP4::Item(TagLib::StringList{
                             TagLib::String(value, TagLib::String::UTF8)}));
        };
        setCustom("SUNO_ID", clip.id);
        setCustom("SUNO_PROMPT", clip.metadata.prompt);
        setCustom("SUNO_STYLE", clip.metadata.tags);
        setCustom("SUNO_MODEL", clip.model_name);

        f.save();
    } else if (ext == ".flac") {
        TagLib::FLAC::File f(path.c_str());
        if (!f.isValid()) {
            LOG_WARN("SunoDownloader: a file is not a readable FLAC file; left untagged");
            return;
        }
        TagLib::Ogg::XiphComment* tag = f.xiphComment(true);
        if (!tag) {
            LOG_WARN("SunoDownloader: no XiphComment available");
            return;
        }

        tag->setTitle(TagLib::String(clip.title, TagLib::String::UTF8));
        tag->setArtist(TagLib::String(clip.display_name, TagLib::String::UTF8));
        tag->addField("LYRICS", TagLib::String(clip.metadata.lyrics, TagLib::String::UTF8));
        tag->addField("SUNO_ID", TagLib::String(clip.id, TagLib::String::UTF8));
        tag->addField("SUNO_PROMPT", TagLib::String(clip.metadata.prompt, TagLib::String::UTF8));

        f.save();
    }
}

/// The `SUNO_ID` embedded in a saved file, or nullopt.
///
/// T0169. tagAudioFile writes this frame for every clip it tags (ID3v2 TXXX for
/// MP3, a XiphComment field for FLAC), which makes it the one value that can
/// tell two files apart when their titles match. resolveDestPath needs it:
/// "is this plain-named file mine, or a different clip's from an earlier
/// session?" is a question only the tag can answer.
///
/// Returns nullopt for a file that cannot be read or that carries no id -- an
/// untagged file from outside the app, or a partial download. Never throws:
/// TagLib's constructors are the only paths that could, and both are caught.
std::optional<std::string> SunoDownloader::embeddedSunoId(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || ec) {
        return std::nullopt;
    }
    try {
        const std::string lower = [](std::string ext) {
            std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return ext;
        }(path.extension().string());

        if (lower == ".mp3") {
            TagLib::MPEG::File f(path.c_str());
            if (!f.isValid() || !f.hasID3v2Tag()) {
                return std::nullopt;
            }
            const TagLib::ID3v2::FrameList frames =
                f.ID3v2Tag()->frameListMap()[ "TXXX" ];
            for (const auto* frame : frames) {
                const auto* txxx =
                    dynamic_cast<const TagLib::ID3v2::UserTextIdentificationFrame*>(frame);
                if (txxx && txxx->description().upper() == "SUNO_ID") {
                    // fieldList()[1], NOT fieldList().toString(): a TXXX list is
                    // ["SUNO_ID", "<value>"], so toString() renders
                    // "SUNO_ID <value>" and could never equal a clip id. The size
                    // check is T0202 — a description with no value is legal ID3 and
                    // indexing [1] read past the end. Keep looking: a later TXXX may
                    // be the well-formed one.
                    const TagLib::StringList fields = txxx->fieldList();
                    if (fields.size() < 2) {
                        continue;
                    }
                    return std::string(fields[1].to8Bit());
                }
            }
            return std::nullopt;
        }

        if (lower == ".flac") {
            // Same FLAC::File + xiphComment() the tagger writes through, so reader
            // and writer cannot disagree about where the field lives.
            TagLib::FLAC::File f(path.c_str());
            if (!f.isValid()) {
                return std::nullopt;
            }
            TagLib::Ogg::XiphComment* tag = f.xiphComment();
            if (!tag) {
                return std::nullopt;
            }
            const TagLib::String value = tag->fieldListMap()["SUNO_ID"].toString();
            if (value.isEmpty()) {
                return std::nullopt;
            }
            return std::string(value.to8Bit());
        }
        return std::nullopt;
    } catch (const std::exception& e) {
        // A malformed tag must not fail a download: the file is simply not
        // identifiable, which resolveDestPath treats like a file with no id. DEBUG
        // so an OOM/bad_alloc is not silently indistinguishable from a bad tag.
        LOG_DEBUG("SunoDownloader: failed to read SUNO_ID tag: {}", e.what());
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

bool SunoDownloader::addAndPlay(const fs::path& path, const std::string& clipId) {
    if (clipId.empty() || !audioEngine_) {
        return false;
    }

    auto& playlist = audioEngine_->playlist();
    const auto previousSize = playlist.size();
    playlist.addFile(path);
    if (playlist.size() == previousSize) {
        return false;
    }

    const auto index = playlist.size() - 1;
    if (!playlist.jumpTo(index)) {
        return false;
    }

    if (const auto current = playlist.currentItem();
        !current || current->path != path) {
        return false;
    }

    // jumpTo() selects, it does not start: onPlaylistCurrentChanged() only resumes
    // a transport already Playing, so a skip while paused stays paused. A play
    // request from a stopped Library is exactly the case left silent, so this must
    // ask for playback.
    audioEngine_->play();

    emit playbackReady(QString::fromStdString(clipId));
    return true;
}

void SunoDownloader::saveLyricsSidecar(const std::string& clipId,
                                      const std::string& json,
                                      const QJsonDocument&,
                                      const std::vector<SunoClip>& clips) {
    auto clip = resolveClip(clips, db_, clipId);
    if (!clip) {
        clip = SunoClip{};
        clip->id = clipId;
    }

    const auto data = LyricsAligner::parseCapturedSunoLyrics(json, *clip);
    if (!data || data->lines.empty()) {
        return;
    }

    // Derived from the audio path, not a second sanitize-and-append, so a
    // disambiguated destination still gets its lyrics beside its own file.
    fs::path audioPath = defaultDestPathFor(clipId);
    if (!fs::exists(audioPath)) {
        return;
    }

    const fs::path srtPath = audioPath.replace_extension(".srt");
    std::ofstream sf(srtPath);
    if (!sf) {
        return;
    }

    auto formatTime = [](double seconds) {
        const int totalMs = static_cast<int>(seconds * 1000.0);
        const int ms = totalMs % 1000;
        const int totalSec = totalMs / 1000;
        const int sec = totalSec % 60;
        const int min = (totalSec / 60) % 60;
        const int hr = totalSec / 3600;
        return std::format("{:02d}:{:02d}:{:02d},{:03d}", hr, min, sec, ms);
    };

    int index = 1;
    for (const auto& line : data->lines) {
        if (line.isInstrumental) {
            continue;
        }
        sf << index++ << "\n"
           << formatTime(line.startTime) << " --> " << formatTime(line.endTime) << "\n"
           << line.text << "\n\n";
    }
}

void SunoDownloader::saveMetadataSidecar(fs::path audioPath, const SunoClip& clip) {
    // T0037: takes the already-resolved path instead of calling resolveDestPath(),
    // which reads the GUI-thread destByClip_/destOwner_ — a data race from the
    // finalize thread. replace_extension keeps the sidecar beside its own file,
    // disambiguated or not; the parameter is by value because replace_extension
    // mutates in place and the caller's copy is not ours to rewrite.
    fs::path sidecar = audioPath.replace_extension(".txt");

    std::ofstream file(sidecar);
    if (file) {
        file << "Title: " << clip.title << "\nArtist: " << clip.display_name << "\nTrack ID: " << clip.id << "\nPrompt: " << clip.metadata.prompt << "\nTags: " << clip.metadata.tags << "\nLyrics:\n" << clip.metadata.lyrics;
    }
}

} // namespace vc::suno
