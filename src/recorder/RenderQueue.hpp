#pragma once
/**
 * @file RenderQueue.hpp
 * Bounded-concurrency scheduling for batch video renders.
 *
 * The seam is job *handout*: this queue knows nothing about GL, libav or
 * AudioFileDecoder; it hands a job to an injected JobRunner and waits to be told
 * what happened. Three facts chose that over DownloadQueue's direct-action seam:
 *
 *  1. The unknown belongs elsewhere. Whether a GL context current on a worker
 *     behaves on macOS is the spike's question; a queue that spawned the thread
 *     would own its affinity, QPA and teardown, and its answer would edit this
 *     file. A handout queue has no opinion.
 *  2. The repo has been bitten by a blocking queue: a worker held in a wait turns
 *     a failed assertion into a 300 s timeout and a SIGABRT that buries the real
 *     message. A runner that returns promptly cannot do that.
 *  3. It makes the ceiling provable: the suite drives a plain lambda, no thread,
 *     no GL, no FFmpeg.
 *
 * The cost is that the executor owns interruption, so `cancel()` offers both a
 * `CancelHook` (for an executor that can be interrupted) and a polled
 * `isCancelRequested()` (for one that cannot).
 *
 * The limit is a real ceiling: `pump()` is the only thing that fills slots, and it
 * checks before every handout. The default is 1 because the spike measured no
 * off-main-thread drawable on macOS — not because of the 8.3 MB readback, which
 * was an argument rather than a measurement.
 *
 * No backoff ladder, unlike DownloadQueue's 1s/4s/16s: that exists for network
 * rate limits. Here the transient failure is a lost GL context, which needs a
 * fresh context, not a wait; a retry is expensive, so `kMaxAttempts` bounds it;
 * immediate re-entry cannot stampede because concurrency is already bounded; and
 * ENOSPC classifies as Permanent, so a full disk fails once instead of occupying
 * a slot. Two containers, `pending_` (FIFO) and `active_`, and a retry re-enters
 * at the FIFO front — the job that just burned three minutes is the one the user
 * is waiting on.
 */

#include "recorder/RenderJob.hpp"

#include <QObject>
#include <QString>

#include <deque>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace vc {

// ── Failure taxonomy ──

/// What the scheduler should do about a reported failure.
enum class RenderFailureKind : u8 {
    /// Not a failure.
    None = 0,
    /// The user stopped it. Terminal, not retryable — see `RenderState::Cancelled`.
    Cancelled = 1,
    /// Worth exactly one more attempt, immediately.
    Transient = 2,
    /// Another attempt cannot help. The slot is released and the job is done.
    Permanent = 3,
};

[[nodiscard]] std::string_view renderFailureKindName(RenderFailureKind kind) noexcept;

/// One errno rule. Named fields so the table documents itself and a test can walk
/// it.
struct RenderErrnoRule {
    int osErrno;
    RenderFailureKind kind;
    /// Why this errno is what it is. Read by a human adding the next entry.
    const char* why;
};

/// The pure classification table. Platform errno constants are guarded: EDQUOT
/// and EROFS do not exist on the Windows CRT.
extern const std::vector<RenderErrnoRule>& renderErrnoRules();

/// What a render worker reports when it stops early.
struct RenderFailure {
    /// The worker's own read of the situation. Used only when `osErrno == 0`.
    RenderFailureKind kind{RenderFailureKind::Transient};
    /// errno or an AVERROR, or 0 when the failure did not come from the OS.
    int osErrno{0};
    /// Never empty. Free text for the receipt's `note`.
    std::string reason;
};

/// Pure: how the scheduler should treat a reported failure.
///
/// `osErrno` overrides the worker's own `kind`: a worker reporting ENOSPC has told
/// the truth about the disk whatever it guessed. That override is why this is a
/// function — the errno table is where the domain knowledge lives.
[[nodiscard]] RenderFailureKind classifyRenderFailure(const RenderFailure& failure);

// ── Batch reporting ──

/// One slot of the pre-allocated batch array, indexed by enqueue position and
/// never by completion order. `framesDone`/`framesExpected` live here, not on the
/// private item, because the batch aggregate is a fold over this array: one source
/// of truth for "how far along is the batch".
struct RenderResult {
    std::string jobId;
    RenderState state{RenderState::Queued};
    u64 framesDone{0};
    u64 framesExpected{0};
    u64 framesWritten{0};
    u64 bytesWritten{0};
    u64 elapsedMs{0};
    RenderFailureKind failureKind{RenderFailureKind::None};
    /// The receipt's note: the diagnosis a human can read.
    std::string note;

    /// 0..100, or -1 when the denominator is unknown. Deliberately not 0: "0% of
    /// nothing" and "0% of a lot" are different claims.
    [[nodiscard]] int progressPercent() const noexcept;
};

/// Honest aggregate: every field a count, and `accountedFor()` checks they add up
/// — a summary that skips a slot is the "short list presented as a total" failure
/// this model exists to prevent.
struct BatchSummary {
    u32 total{0};
    u32 completed{0};
    u32 completedPartial{0};
    u32 failedRetryable{0};
    u32 failedPermanent{0};
    u32 cancelled{0};
    /// Still queued or rendering.
    u32 outstanding{0};

    /// Terminal slots.
    [[nodiscard]] u32 settled() const noexcept;
    /// `settled() + outstanding()`, which must equal `total`.
    [[nodiscard]] u32 accountedFor() const noexcept;
    /// Jobs that reached the file whole. The number a user means by "done".
    [[nodiscard]] u32 fullyRendered() const noexcept;
    /// Everything that did not reach the file whole: partial, failed, cancelled.
    /// "How many"; `idsNotFullyRendered` is "which".
    [[nodiscard]] u32 notFullyRendered() const noexcept;
    /// Every slot is terminal and there was at least one.
    [[nodiscard]] bool isSettled() const noexcept;
};

/// Pure fold over the batch array. Free function so the honest-aggregate claim is
/// testable without a queue, a runner, or a filesystem.
[[nodiscard]] BatchSummary summarise(std::span<const RenderResult> results);

/// Frame-weighted batch progress, 0..100, or -1 when no slot declares a
/// denominator.
///
/// Weighted by frames, not job count: with one 1800-frame job and three 10-frame
/// jobs, "1 of 4 done" reads 25% while 98% of the work is on disk. A percentage
/// that lies about effort is worse than none.
[[nodiscard]] int batchProgressPercent(std::span<const RenderResult> results);

// ── The queue ──

/// Handed one job the moment a slot frees. Must return promptly: the real
/// executor posts the render to its own thread and reports back through
/// `reportProgress` / `finish` / `fail`.
///
/// The job arrives by value and the executor keeps it: the queue may destroy its
/// own copy the instant this returns, reentrantly included.
using JobRunner = std::function<void(RenderJob job)>;

/// Optional out-of-band interruption for a job already handed out, e.g.
/// `avcodec` interrupt callbacks or `QThread::requestInterruption`. Installed by
/// the executor; without it `cancel()` is a polled flag instead.
using CancelHook = std::function<void(const std::string& jobId)>;

/// Bounded-concurrency FIFO scheduler for render jobs, with a durable receipt per
/// job and an aggregate that accounts for every slot.
class RenderQueue : public QObject {
    Q_OBJECT

public:
        /// ONE, and that is a measurement.
///
/// It was 2, from an untested argument about GL context, encoder thread, demuxer
/// and 8.3 MB readback on a four-core box. OffscreenRenderSpike refutes the
/// premise on macOS: there is no off-main-thread drawable at all, so a second job
/// cannot have a worker context and the ceiling is 1 whatever RAM the readback
/// costs.
///
/// Not thread *affinity*: a worker-created context is fine (CGLSetCurrentContext
/// succeeds, GL 4.1), but framebuffer 0 there is GL_FRAMEBUFFER_UNDEFINED because
/// every route to a worker drawable is gone — CGLCreatePBuffer (removed 10.7),
/// QWindow::create() on a worker, Qt's makeCurrent(QWindow*) guard, raw
/// NSOpenGLContext setView: (SIGILL in AppKit). QOffscreenSurface yields a
/// working context with no colour buffer.
///
/// Shape: one long-lived context and pm::Engine on the GUI thread, N jobs
/// interleaving frames through it, each with its own encoder. Parallelism moves
/// from contexts to encoders, and this ceiling bounds encoders, not GL.
///
/// On a platform where a worker can have a drawable, set this from
/// offscreenVerdictMaxConcurrency(), which returns -1 for Supported so no ceiling
/// is invented before the frame-cost pass measures one. Never raise it because a
/// machine has spare cores.
static constexpr int kDefaultMaxConcurrent = 1;
    /// One retry, immediately. Not a ladder; see the file header.
    static constexpr int kMaxAttempts = 2;

    /// Requires a runner: a queue that accepted jobs it could never start would
    /// stall with no cause — the `SunoWorkspace` registration trap again.
    explicit RenderQueue(JobRunner runner, QObject* parent = nullptr);
    ~RenderQueue() override;

    RenderQueue(const RenderQueue&) = delete;
    RenderQueue& operator=(const RenderQueue&) = delete;

    void setMaxConcurrent(int maxConcurrent);
    [[nodiscard]] int maxConcurrent() const noexcept { return maxConcurrent_; }

    void setMaxAttempts(int maxAttempts);
    [[nodiscard]] int maxAttempts() const noexcept { return maxAttempts_; }

    void setCancelHook(CancelHook hook);

    /// Admit a job. The slot is allocated before the pump, so the batch array stays
    /// in enqueue order however the jobs finish.
    ///
    /// Returns the current state — `Queued` if full, `Rendering` if a slot was
    /// free (the pump runs the runner before returning) — or the `JobError`
    /// verbatim when `validate()` rejects the job or its id is already in the
    /// batch.
    std::expected<RenderState, JobError> enqueue(RenderJob job);

    /// Ask a job to stop. Queued jobs are removed at once; in-flight ones are
    /// marked, and interrupted if a hook is installed.
    ///
    /// False for an unknown or terminal id. A cancel is a *request*: an executor
    /// that reports a successful finish first keeps `Completed`, because the
    /// worker's report is ground truth about what reached the file.
    bool cancel(const std::string& jobId);

    /// Whether `cancel()` was asked for this id. For an executor with no
    /// `CancelHook`, this is polled between frames.
    [[nodiscard]] bool isCancelRequested(const std::string& jobId) const noexcept;

    /// Report decoded frames. Cheap and idempotent; a non-monotonic value is
    /// ignored rather than clamped, because a backwards report means the executor
    /// is confused and accepting it would corrupt the aggregate.
    bool reportProgress(const std::string& jobId, u64 framesDone);

    /// Report a finished render. Frame and byte counts are taken as reported; the
    /// state is decided here from the expected frames, so a worker claiming
    /// `Completed` with 400 of 1800 frames lands in `CompletedPartial` rather than
    /// certifying a lie. A non-terminal receipt is rejected.
    bool finish(const std::string& jobId, RenderReceipt receipt);

    /// Report a failure. Classified by `classifyRenderFailure`; a transient
    /// failure with attempts left is re-queued at the FIFO front, anything else
    /// settles.
    bool fail(const std::string& jobId, RenderFailure failure);

    [[nodiscard]] bool isEmpty() const noexcept {
        return pending_.empty() && active_.empty();
    }
    [[nodiscard]] int activeCount() const noexcept {
        return static_cast<int>(active_.size());
    }
    [[nodiscard]] int queuedCount() const noexcept {
        return static_cast<int>(pending_.size());
    }

    [[nodiscard]] std::size_t batchSize() const noexcept { return results_.size(); }
    [[nodiscard]] std::span<const RenderResult> results() const noexcept {
        return results_;
    }
    [[nodiscard]] std::span<const RenderResult> results() noexcept { return results_; }
    [[nodiscard]] BatchSummary summary() const { return summarise(results_); }
    [[nodiscard]] int batchProgressPercent() const {
        return vc::batchProgressPercent(results_);
    }

    /// Stable 1-based index in enqueue order, or 0 if unknown. Stable because a
    /// retry re-enters at the FIFO front: the queue position moves, this does not.
    [[nodiscard]] std::size_t batchPosition(const std::string& jobId) const noexcept;

    /// Live jobs ahead of this one in `pending_`. 0 for a job that is not queued,
    /// including one that is running.
    [[nodiscard]] int waitingAhead(const std::string& jobId) const noexcept;

    [[nodiscard]] const RenderJob* job(const std::string& jobId) const noexcept;
    [[nodiscard]] RenderState stateOf(const std::string& jobId) const noexcept;

    /// Ids of every slot that did not reach the file whole, in enqueue order.
    /// "Which" to `notFullyRendered`'s "how many" — "3 of 10 done" cannot tell a
    /// settled batch from a running one.
    [[nodiscard]] std::vector<std::string> idsNotFullyRendered() const;

    /// Drop the accumulated batch and start a new one. Live jobs are untouched and
    /// keep writing into their slots.
    ///
    /// COMPACTING, not truncating — a memory-safety distinction. `resultIndex` is
    /// stamped at enqueue and indexed unchecked, so emptying the vector left every
    /// live job holding an index into freed storage (read then write past the end
    /// on the next progress report). Only settled entries are dropped and survivors
    /// are renumbered, so a batch continues from the jobs still running.
    void clearBatch();

signals:
    /// Per-job state and progress feed. `state` is a `RenderState` ordinal,
    /// `progressPercent` 0..100 or -1 when unknown.
    void jobStateChanged(const QString& jobId, int state, int progressPercent);
    /// Batch aggregate. `settled` counts terminal slots, `total` is the batch
    /// size, `percent` is frame-weighted or -1.
    void batchProgressChanged(int settled, int total, int percent);
    /// Emitted once when the queue drains, edge-triggered so an idle queue stays
    /// silent.
    void queueIdle();

private:
    struct Item {
        RenderJob job;
        RenderState state{RenderState::Queued};
        /// Attempts consumed so far; `kMaxAttempts` in total.
        int attempts{0};
        bool cancelRequested{false};
        /// Index into `results_`. Stored rather than looked up so a retry never
        /// has to re-search for its own slot.
        std::size_t resultIndex{0};
    };

    [[nodiscard]] Item* findItem(const std::string& jobId) noexcept;
    [[nodiscard]] const Item* findItem(const std::string& jobId) const noexcept;
    /// Lookup in `results_`, the duplicate-id authority: every live job has a
    /// slot, so the array covers both cases.
    [[nodiscard]] std::size_t findResult(const std::string& jobId) const noexcept;

    void pump();
    void runJob(Item& item);
    void setState(Item& item, RenderState state);
    void publishProgress(Item& item, u64 framesDone);
    /// Fill the batch slot, write the receipt, release the slot, pump.
    ///
    /// Takes the id by value and erases from both containers last: erasing
    /// destroys the `Item`, so an id borrowed from `item.job.id` would dangle — a
    /// use-after-free this class once had. Erasing here also means no caller needs
    /// to know which container held its job.
    void settle(std::string jobId, Item& item, RenderState state, u64 framesWritten,
                u64 bytesWritten, u64 elapsedMs, RenderFailureKind failureKind,
                std::string note);
    void eraseEverywhere(const std::string& jobId) noexcept;
    void checkIdle();
    void emitBatchProgress();

    JobRunner runner_;
    CancelHook cancelHook_;
    int maxConcurrent_{kDefaultMaxConcurrent};
    int maxAttempts_{kMaxAttempts};
    bool idleEmitted_{true};
    /// Reentrancy guard: a runner may finish a job inside the handout and settling
    /// pumps, which would hand out the next job while the previous runner is still
    /// on the stack.
    bool pumping_{false};
    int lastBatchPercent_{-2};

    std::deque<std::unique_ptr<Item>> pending_;
    std::vector<std::unique_ptr<Item>> active_;
    /// Pre-allocated by enqueue order. The batch's single source of truth.
    std::vector<RenderResult> results_;
};

} // namespace vc
