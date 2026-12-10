/*
 * ChadVis - ProjectM 4.0 Qt Frontend
 * Copyright (c) 2026 Nsomnia
 */

#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace vc::suno {

namespace fs = std::filesystem;

/// Lifecycle of a single download item. Carried through signals as a plain
/// int so QML consumers do not need metatype registration for the enum.
enum class DownloadState : int {
    Queued = 0,
    Downloading = 1,
    Completed = 2,
    FailedRetryable = 3, // retries exhausted; a later re-enqueue may succeed
    FailedPermanent = 4, // server refused (4xx); retrying will not help
    Cancelled = 5,
};

[[nodiscard]] constexpr const char* toString(DownloadState state) {
    switch (state) {
        case DownloadState::Queued:
            return "queued";
        case DownloadState::Downloading:
            return "downloading";
        case DownloadState::Completed:
            return "completed";
        case DownloadState::FailedRetryable:
            return "failed-retryable";
        case DownloadState::FailedPermanent:
            return "failed-permanent";
        case DownloadState::Cancelled:
            return "cancelled";
    }
    return "unknown";
}

[[nodiscard]] constexpr bool isTerminal(DownloadState state) {
    return state == DownloadState::Completed || state == DownloadState::FailedRetryable ||
           state == DownloadState::FailedPermanent || state == DownloadState::Cancelled;
}

/// How a finished reply should be treated by the scheduler.
enum class FailureKind { None, Cancelled, Retryable, Permanent };

/// Pure classification: HTTP 5xx retryable; 4xx permanent except 408/429;
/// transport-level errors retryable except auth/permission denials.
[[nodiscard]] FailureKind classifyFailure(QNetworkReply::NetworkError err, int httpStatus);

/// Pure exponential backoff ladder: 1s / 4s / 16s (capped) for attempts 0,1,2...
[[nodiscard]] constexpr std::int64_t backoffBaseMs(int attemptZeroBased) {
    if (attemptZeroBased < 0) attemptZeroBased = 0;
    if (attemptZeroBased > 2) attemptZeroBased = 2;
    return 1000LL << (2 * attemptZeroBased);
}

/// Backoff with uniform jitter in +/-20% so parallel failures do not sync up.
[[nodiscard]] std::int64_t backoffWithJitterMs(int attemptZeroBased, std::mt19937& rng);

/// Clamp for a server-supplied `Retry-After`, in ms. The ceiling matters:
/// `Retry-After: 3600` would hold one of `maxConcurrent_` (3) slots for an hour —
/// the wedge this class exists to prevent. The floor stops a "retry now" server
/// from spinning the ladder at line rate.
inline constexpr std::int64_t kMinRetryAfterMs = 1000;
inline constexpr std::int64_t kMaxRetryAfterMs = 60000;

/// Parse an RFC 9110 `Retry-After` (delta-seconds or HTTP-date). `nullopt` means
/// "unparseable, use the ladder" — never a guess, never an exception.
/// `nowEpochSecs` is injected so the date form is testable without a frozen clock.
[[nodiscard]] std::optional<std::int64_t> parseRetryAfter(const QByteArray& headerValue,
                                                          std::int64_t nowEpochSecs);

/// Delay before the next attempt: a server hint wins over the ladder, clamped.
/// The hint gets positive jitter only (0..+20%) because it is a floor the server
/// asked us to respect; the ladder keeps symmetric ±20% as our own choice.
[[nodiscard]] std::int64_t
retryDelayMs(int attemptZeroBased, std::optional<std::int64_t> retryAfterSecs, std::mt19937& rng);

/// Outcome of one `QIODevice::write()` on the scratch file.
enum class SinkWrite {
    /// Every byte landed.
    Complete,
    /// Some but not all bytes landed. The file is now a prefix of the payload,
    /// so it must never be renamed into place.
    Short,
    /// The device refused outright (-1).
    Failed,
};

/// Pure classification of a sink write, mirroring `vc::WriteOutcome` for FFmpeg
/// muxer returns: `QFile::write()` returns the byte count or -1, so both damage
/// modes collapse to one test.
[[nodiscard]] constexpr SinkWrite classifySinkWrite(qint64 written, qint64 wanted) {
    if (written < 0) return SinkWrite::Failed;
    return (written >= wanted) ? SinkWrite::Complete : SinkWrite::Short;
}

/// Why the scratch path could not be claimed for an attempt.
enum class PartOpenError {
    /// Another live writer holds an exclusive lock on the path right now.
    Collision,
    /// The open failed for a reason other than "already exists", or the open
    /// itself failed. Nothing was created.
    Failed,
};

[[nodiscard]] constexpr const char* toString(PartOpenError error) {
    switch (error) {
        case PartOpenError::Collision:
            return "collision";
        case PartOpenError::Failed:
            return "failed";
    }
    return "unknown";
}

/// User-facing wording for the self-inflicted failure reasons. Exported and pure
/// so a test asserts the text. Deliberately clip-id-free: these go to the durable
/// runtime log (attached to issues) and a clip id is an account-linked
/// identifier — the item is identified by its state signal (T0109).
[[nodiscard]] std::string byteCapReason(qint64 limitBytes, qint64 seenBytes);
[[nodiscard]] std::string shortWriteReason(qint64 offsetBytes, qint64 wantedBytes,
                                           qint64 writtenBytes,
                                           std::string_view deviceError);
/// A 2xx that delivered fewer bytes than the transfer promised. Retryable
/// wording, not terminal: a truncated connection is a transient condition.
[[nodiscard]] std::string shortDownloadReason(qint64 receivedBytes, qint64 expectedBytes);

/// Injectable seam: unit tests hand back scripted fake replies and never
/// touch the network. Production uses the single adopted QNetworkAccessManager.
using ReplyFactory = std::function<QNetworkReply*(const QNetworkRequest&)>;

/// Injectable scratch sink. Production returns a QFile opened
/// `WriteOnly|NewOnly` and locked; a test may substitute any QIODevice, the only
/// portable way to induce a write failure (a unit test may not fill a disk). The
/// path is passed so an injected opener can honour it.
using PartOpener = std::function<std::unique_ptr<QIODevice>(const std::string& partPath)>;

/// Bounded-concurrency FIFO download scheduler with automatic retry,
/// cancellation, and .part atomic-rename finalization.
class DownloadQueue : public QObject {
    Q_OBJECT

public:
    static constexpr int kDefaultMaxConcurrent = 3;
    static constexpr int kMaxAttempts = 3;
    static constexpr const char* kPartSuffix = ".part";

    /// Idle (stall) timeout for the media request, in milliseconds.
    ///
    /// Qt's `DefaultTransferTimeoutConstant` is 30000 and restarts on every chunk,
    /// so it means "no data exchanged" — a stall deadline, NOT a total transfer
    /// deadline. A 200 MB clip on a slow link must not be killed for taking ten
    /// minutes, while a socket quiet for 30 s is dead. Worst-case wedge stays
    /// bounded: three 30 s attempts plus the 1 s + 4 s ladder returns a stuck slot
    /// inside ~95 s.
    ///
    /// Complementary to the byte cap — this catches a dead socket, the cap catches
    /// a trickling server. Neither catches the other.
    static constexpr int kDefaultTransferTimeoutMs = 30'000;

    /// Hard ceiling on one item's bytes: a broken origin can stream forever, and
    /// at `maxConcurrent_` 3 an unbounded item disk-wedges long before it is a
    /// memory problem. 256 MiB is ~13x the largest sane payload (an 8-minute
    /// 320 kbps track is 19.2 MB), so it never fires on legitimate media and caps
    /// the worst case at 768 MiB. Lossless masters need a different ceiling; zero
    /// disables the cap.
    static constexpr qint64 kDefaultMaxBytesPerItem = 256LL * 1024 * 1024;

    /// Production constructor. Adopts an existing manager (reparented here)
    /// or lazily creates exactly one; ad-hoc per-download managers are banned.
    explicit DownloadQueue(QNetworkAccessManager* adoptedManager = nullptr,
                           QObject* parent = nullptr);
    /// Test constructor: replies come from the injected factory only.
    explicit DownloadQueue(ReplyFactory factory, QObject* parent = nullptr);
    /// Test constructor that also substitutes the scratch sink, so a write()
    /// failure is reachable without filling a disk.
    DownloadQueue(ReplyFactory factory, PartOpener partOpener, QObject* parent = nullptr);
    ~DownloadQueue() override;

    DownloadQueue(const DownloadQueue&) = delete;
    DownloadQueue& operator=(const DownloadQueue&) = delete;

    void setMaxConcurrent(int maxConcurrent);
    [[nodiscard]] int maxConcurrent() const { return maxConcurrent_; }

    /// Stall deadline in ms; 0 disables it. Applies to the next attempt of
    /// every item, live ones included at their next request build.
    void setTransferTimeoutMs(int ms);
    [[nodiscard]] int transferTimeoutMs() const { return transferTimeoutMs_; }

    /// Per-item byte ceiling; 0 or negative disables it.
    void setMaxBytesPerItem(qint64 bytes);
    [[nodiscard]] qint64 maxBytesPerItem() const { return maxBytesPerItem_; }

    /// FIFO enqueue. Duplicate ids among live items are rejected gracefully.
    bool enqueue(std::string clipId, std::string url, std::filesystem::path destPath);

    /// Aborts the in-flight reply and dequeues queued items for this id.
    /// Graceful no-op when the id is unknown or already terminal.
    bool cancel(const std::string& clipId);

    [[nodiscard]] bool isEmpty() const {
        return pending_.empty() && waiting_.empty() && active_.empty();
    }
    [[nodiscard]] int activeCount() const { return static_cast<int>(active_.size()); }
    [[nodiscard]] int queuedCount() const { return static_cast<int>(pending_.size()); }
    [[nodiscard]] int waitingCount() const { return static_cast<int>(waiting_.size()); }

signals:
    /// Per-item progress/state feed (percent is 0..100 while downloading).
    void itemStateChanged(const QString& clipId, int state, int progressPercent);
    /// Emitted once whenever the last item drains out of the queue.
    void queueIdle();

private:
    /// Why an attempt is torn down before the reply finished. Kept on the item
    /// because aborting re-enters through finished(), and the classification that
    /// must win there is ours, not whatever error the transport reports.
    enum class AbortCause { None, ByteCap, ShortWrite, ShortDownload, Collision, OpenFailed };

    /// Shared by the containers and by every reply callback, which holds only a
    /// `std::weak_ptr`: retire() drops the last reference on the same call that
    /// publishes a terminal state, so a late callback finds an expired pointer and
    /// does nothing instead of dereferencing freed memory.
    struct Item {
        std::string clipId;
        std::string url;
        std::filesystem::path destPath;
        DownloadState state{DownloadState::Queued};
        int attempts{0}; // completed attempts (failures consumed)
        int progressPercent{-1};
        qint64 bytesReceived{0}; // bytes this queue accepted from the reply
        /// Bytes promised for this attempt: the downloadProgress total when
        /// reported, else Content-Length at finalize. 0 means no total was ever
        /// known — the one shape the short-body guard must NOT fail.
        qint64 expectedTotal{0};
        bool finishing{false}; // swallow further callbacks for this reply
        /// True only between a successful exclusive open and the next rename.
        /// Every `.part` removal is gated on it, so the queue only ever deletes
        /// scratch space it created — a locked path is not ours to unlink.
        bool ownsPart{false};
        AbortCause abortCause{AbortCause::None};
        std::string abortReason;
        QPointer<QNetworkReply> reply;
        std::unique_ptr<QIODevice> partFile;
    };

    [[nodiscard]] std::filesystem::path partPathFor(const std::filesystem::path& dest) const;

    /// Raw pointer for synchronous lookups only -- always while one of the
    /// containers still holds a reference.
    Item* findItem(const std::string& clipId);
    std::shared_ptr<Item> takeFromActive(const std::string& clipId);
    QNetworkReply* makeReply(const QNetworkRequest& request);
    void pump();
    void startItem(const std::shared_ptr<Item>& item);
    /// Claims the scratch path and produces the sink. Reclaim-vs-collide is
    /// resolved here; `item.abortReason` carries the user-facing sentence.
    std::expected<std::unique_ptr<QIODevice>, PartOpenError> openPart(Item& item);
    void onData(Item& item);
    void onProgress(Item& item, qint64 received, qint64 total);
    void onFinished(Item& item, QNetworkReply& reply);
    void handleFailure(Item& item, QNetworkReply* reply, FailureKind kind);
    /// Closes the sink without unlinking, so finalizeSuccess can rename the
    /// scratch file into place. Every non-success path uses dropPart() instead.
    void closeSink(Item& item);
    /// Closes and removes the `.part`, if and only if this queue created it.
    void dropPart(Item& item);
    /// Records a self-inflicted cause and aborts the reply, letting finished()
    /// apply the state. Aborting is the teardown, never the classification. Only
    /// valid once item.reply is set.
    void failItem(Item& item, AbortCause cause, std::string reason);
    void finishCancelled(Item& item, QNetworkReply& reply);
    void finalizeSuccess(Item& item, QNetworkReply& reply);
    void resumeWaiting(const std::string& clipId);
    void setState(Item& item, DownloadState state);
    void retire(const std::string& clipId);
    void checkIdle();

    ReplyFactory factory_;
    PartOpener partOpener_;
    QNetworkAccessManager* nam_{nullptr}; // owned via QObject parenting
    int maxConcurrent_{kDefaultMaxConcurrent};
    int transferTimeoutMs_{kDefaultTransferTimeoutMs};
    qint64 maxBytesPerItem_{kDefaultMaxBytesPerItem};
    bool idleEmitted_{true};
    std::mt19937 rng_{std::random_device{}()};

    // pending_ is FIFO; waiting_ holds items inside their backoff delay; active_
    // holds open transfers.
    std::deque<std::shared_ptr<Item>> pending_;
    std::vector<std::shared_ptr<Item>> waiting_;
    std::vector<std::shared_ptr<Item>> active_;
};

} // namespace vc::suno