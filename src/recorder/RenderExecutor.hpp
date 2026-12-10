#pragma once
/**
 * @file RenderExecutor.hpp
 * Owns the GL side of a batch render and interleaves N jobs through one context,
 * because no off-main-thread drawable exists.
 *
 * Shaped by OffscreenRenderSpike, measured on macOS 14.8.8 / Qt 6.11.1 / cocoa:
 *
 *  1. A GL context works off the main thread; a *drawable* does not.
 *     CGLSetCurrentContext succeeds on a worker and reports GL 4.1, but
 *     framebuffer 0 there is GL_FRAMEBUFFER_UNDEFINED — and the same offscreen
 *     surface fails identically on the GUI thread, while a window-backed surface
 *     there is complete (230383/230400 non-zero bytes, sentinel held). The
 *     variable is the drawable, not the thread: CGLCreatePBuffer is gone since
 *     10.7, QWindow::create() on a worker throws, and raw NSOpenGLContext +
 *     setView: SIGILLs inside AppKit.
 *  2. The ceiling is 1 (RenderQueue::kDefaultMaxConcurrent) for affinity, not for
 *     the 8.3 MB readback. Parallelism therefore moves to encoders.
 *  3. Two live contexts on the GUI thread cost 31.7 ms/frame against 31.4 for
 *     one — ~1%, alternating. That makes "second context *and* second pm::Engine,
 *     both on the GUI thread, not the live one" measured rather than hoped.
 *  4. Teardown per cycle: context only +10 KiB, context + pm::Engine +175 KiB,
 *     + readback +350 KiB. The growth is booting projectM per cycle, so one
 *     long-lived engine gives a per-job GL cost of zero by construction.
 *  5. One frame: 31.4 ms mean / 25.4 min / 28.4 p95 / 30.3 max at 320x180, below
 *     encode resolution. Re-measure at 1920x1080 before quoting wall clock.
 *
 * Policy: deficit-free round robin over a frame quantum. Per-frame round robin
 * pays one Engine::loadPreset (synchronous read + shader compile on the GUI
 * thread) per frame — 10800 of them for a 10800-frame job. Priority by
 * frames-remaining is unfair, needs a comparator over a value that changes every
 * frame, and couples the long job to short arrivals. `quantum = 8` is derived from
 * cancel latency (a cancel lands within one quantum, ~250 ms at 31.4 ms/frame),
 * not from a measured switch cost: loadPreset was never timed, which is why
 * quantumFrames is a config field.
 *
 * What the policy does buy: with maxConcurrent above 1 the short job in a batch
 * stays live and finishes at ~7% overrun instead of waiting out a separate
 * admission behind a saturated context.
 *
 * Not sharing the live visualizer's engine: one engine means one preset state,
 * one audio stream and one window, so the live preview could not show its own
 * preset mid-batch and setAudioQueue would be repointed per frame. Measurement
 * (3) makes a second context affordable, so the executor owns its own context,
 * pm::Engine and QWindow and contends only for the GUI thread.
 *
 * Per-job setup (avformat_open_input, avio_open + write_header) is blocking I/O,
 * tens of ms each, so it runs on the slot's pump thread — never in JobRunner,
 * which the queue calls synchronously on the GUI thread. The GUI thread does GL,
 * submitVideoFrame and one relaxed atomic store per quantum.
 *
 * Audio gate: AudioQueue is bounded and drops when full, and a dropped audio frame
 * is a permanent A/V desync. Unreachable here because audio owed derives from
 * frames produced (sampleRate / fps per frame, not wall clock), because the GUI
 * thread will not render a frame whose audio has not arrived
 * (ScheduleSlot::audioBehind), and because a refused push is counted into the
 * receipt rather than retried.
 *
 * FrameInterleaver is a pure value type — no GL, clock or FFmpeg — which is the
 * only reason the interleaving claim is provable rather than asserted by reading.
 *
 * There is no RenderFrameBackend implementation yet: it needs a window-backed
 * surface, and the only one in the tree belongs to VisualizerWindow. That is
 * either a second hidden QWindow or a refactor handing the live window's context
 * to both owners — a runtime decision with a measurement attached. Until then the
 * executor refuses to start a batch rather than report progress it cannot deliver.
 */

#include "recorder/RenderVerdict.hpp"
#include "recorder/RenderJob.hpp"
#include "recorder/RenderQueue.hpp"
#include "util/Types.hpp"

#include <QObject>
#include <QTimer>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vc {

class AudioQueue;

// ── 1. The pure interleaving policy ──

/// Frames one job gets per `FrameInterleaver::next()`. 8 frames is ~250 ms at
/// 31.4 ms/frame, which is what bounds cancel latency; see the file header.
inline constexpr u32 kDefaultQuantumFrames = 8;

/// While the live visualizer is exposed, one frame per turn. The live view gets
/// a render pass between every batch frame instead of every eighth one; see
/// `RenderExecutor::setLiveVisualizerActive`.
inline constexpr u32 kLiveVisualizerQuantumFrames = 1;

/// Backstop for a job whose `expectedFrames` is 0 (legal, reported as -1%
/// progress): an unbounded renderer plus a misbehaving decoder is an infinite
/// job. Three hours at 60 fps.
inline constexpr u64 kDefaultFrameCap = 60 * 60 * 60 * 3;

/// What the policy needs about one in-flight job. A value, not a job reference:
/// the class is GL-free so a table can drive it in a test.
struct ScheduleSlot {
    std::string jobId;
    u64 framesDone{0};
    /// 0 means unknown: the slot then runs to `kDefaultFrameCap` instead of to a
    /// fabricated denominator.
    u64 framesExpected{0};
    /// `RenderQueue::isCancelRequested` for this id.
    bool cancelRequested{false};
    /// Audio is behind the frame cursor. See @section The audio gate.
    bool audioBehind{true};
};

/// One decision, naming exactly one slot: a round robin, not a planner.
enum class SlotVerdict : u8 {
    /// Spend up to `frames` GL frames on it.
    Render = 0,
    /// Every slot is blocked. Render nothing, drop nothing.
    Skip = 1,
    /// The job reached its last expected frame. Stop the encoder, take a receipt,
    /// report `RenderQueue::finish`, drop the slot.
    Finish = 2,
    /// Cancelled or failed. Stop, report `RenderQueue::fail`, drop the slot.
    Retire = 3,
};

[[nodiscard]] std::string_view slotVerdictName(SlotVerdict verdict) noexcept;

struct ScheduleStep {
    std::size_t slotIndex{0};
    SlotVerdict verdict{SlotVerdict::Render};
    /// 1..`quantum`. Exactly 0 whenever `verdict != Render`.
    u32 frames{0};
    std::string jobId;
    /// Slots stepped over as `audioBehind`. Counted, not hidden: a persistently
    /// blocked job must show up as a diagnostic, not as mysterious slowness.
    u32 skippedBehind{0};
};

/// The interleaving policy as a pure value type: no GL, clock, FFmpeg or projectM.
///
/// `sync()` takes the whole table every pass, so no incremental bookkeeping can
/// drift from the executor, and rotation is slot-index (handout) order, which is
/// what makes the output deterministic.
class FrameInterleaver {
public:
    FrameInterleaver() = default;
    FrameInterleaver(u32 quantumFrames, u64 frameCap = kDefaultFrameCap);

    FrameInterleaver(const FrameInterleaver&) = delete;
    FrameInterleaver& operator=(const FrameInterleaver&) = delete;

    /// Replace the slot table. A slot whose `jobId` is absent is dropped, which
    /// is how a retired job leaves the rotation without a second call site.
    void sync(std::vector<ScheduleSlot> table);

    /// The decision for this pass. Advances the rotation by one slot.
    [[nodiscard]] ScheduleStep next() noexcept;

    void setQuantumFrames(u32 frames) noexcept;
    [[nodiscard]] u32 quantumFrames() const noexcept { return quantumFrames_; }

    /// 1 while the live visualizer is exposed. See `kLiveVisualizerQuantumFrames`.
    void setLiveVisualizerActive(bool active) noexcept;
    [[nodiscard]] bool liveVisualizerActive() const noexcept { return liveVisualizer_; }

    void setFrameCap(u64 cap) noexcept { frameCap_ = cap; }

    [[nodiscard]] std::size_t size() const noexcept { return slots_.size(); }
    /// Not `slots()`: Qt's `slots` macro is live here (no QT_NO_KEYWORDS), and an
    /// empty macro before a return type loses the declaration.
    [[nodiscard]] std::span<const ScheduleSlot> slotTable() const noexcept { return slots_; }

private:
    [[nodiscard]] bool exhausted(const ScheduleSlot& slot) const noexcept;

    std::vector<ScheduleSlot> slots_;
    /// Index of the slot to consider on the next `next()`. Wraps.
    std::size_t cursor_{0};
    u32 quantumFrames_{kDefaultQuantumFrames};
    u64 frameCap_{kDefaultFrameCap};
    bool liveVisualizer_{false};
};

/// Pure: which scene covers `frameIndex`, nullopt past the end. The executor
/// switches preset only when this index changes, so 12 scenes of 150 frames pay
/// 12 loadPreset calls rather than 1800. `crossfadeSeconds` is the backend's.
[[nodiscard]] std::optional<std::size_t> sceneIndexForFrame(const RenderJob& job,
                                                            u64 frameIndex) noexcept;

// ── 2. Verdict to concurrency ──

/// What the measured platform verdict means for an executor's shape.
enum class RenderTopology : u8 {
    /// No drawable anywhere. A batch cannot run and must say so rather than
    /// writing a black file.
    Unsupported = 0,
    /// One context, one engine, on the GUI thread. Several jobs interleave
    /// frames through it. **This is what `RenderExecutor` implements.**
    GuiThreadShared = 1,
    /// One context on the GUI thread, one job at a time. Also this class, with
    /// the interleave depth pinned to 1 by the caller.
    GuiThreadExclusive = 2,
    /// N contexts on N worker threads. A different executor with a different
    /// lifetime model; `RenderExecutor` must refuse rather than fake it.
    WorkerPerJob = 3,
};

[[nodiscard]] std::string_view renderTopologyName(RenderTopology topology) noexcept;

/// What a bounded frame-cost pass measured.
struct FrameCalibration {
    u32 frames{0};
    double meanFrameMs{0.0};
    bool measured{false};
};

struct ConcurrencyDecision {
    RenderTopology topology{RenderTopology::Unsupported};
    /// A value for `RenderQueue::setMaxConcurrent`. Never negative.
    int maxConcurrent{1};
    /// True when a platform permitted workers but nobody has run the frame-cost
    /// pass, so no ceiling follows from the verdict alone.
    bool requiresCalibration{false};
    /// Never empty. A log line and a UI string, and the reason this function
    /// returns a struct rather than an int.
    std::string reason;
};

/// Pure: measured verdict plus, if it has run, a frame-cost pass becomes a
/// topology and a ceiling.
///
/// The macOS answer is a topology, not a number: `NeedsMainThread` means jobs
/// share one context, so the ceiling is how many to interleave
/// (`kDefaultInterleaveDepth`); `Supported` means a context per worker thread,
/// which this class does not implement, so it reports `WorkerPerJob` and refuses.
/// `offscreenVerdictMaxConcurrency()`'s -1 is deliberately not turned into a
/// number: that guess is what the spike was commissioned to replace.
[[nodiscard]] ConcurrencyDecision decideConcurrency(RenderThreadVerdict verdict,
                                                    const FrameCalibration& calibration,
                                                    double throughputBudgetMs) noexcept;

/// Jobs kept interleaved through the one context when the platform needs the GUI
/// thread. Above 1 on purpose: under interleaving the ceiling no longer bounds
/// contexts, it bounds admissions — which decides whether a 10-second job in a
/// batch waits behind a 3-minute one or shares the context with it.
inline constexpr int kDefaultInterleaveDepth = 4;

/// Cap on a calibrated ceiling: eight live VideoRecorderCores is eight FFmpeg
/// encoder threads, and the frame-cost pass says nothing about their memory.
inline constexpr int kCalibratedCeilingCap = 8;

/// Wall clock a batch may claim per `renderTurn` before yielding: one quantum
/// (~250 ms at 31.4 ms/frame), long enough to amortise the turn and short enough
/// that the event loop runs twice a second.
inline constexpr double kDefaultThroughputBudgetMs = 250.0;

// ── 3. The GL seam ──

/// Everything the executor needs from outside, and the only interface here that
/// touches a drawable.
///
/// No implementation yet: it needs a window-backed surface (an offscreen one has
/// no colour buffer) and the only one in the tree belongs to `VisualizerWindow`.
class RenderFrameBackend {
public:
    virtual ~RenderFrameBackend() = default;

    /// Called once on the GUI thread, before the first quantum. Context, surface
    /// and `pm::Engine` creation is deliberately outside every job's lifetime:
    /// booting projectM per cycle measured +175 KiB/cycle.
    [[nodiscard]] virtual std::expected<void, std::string> create() = 0;

    /// Tear down the context, the surface and the engine. Called once, when the
    /// executor is destroyed or the last job leaves.
    virtual void destroy() = 0;

    /// Absolute preset path for a `RenderJob::scenes[].presetName`; the schema
    /// stores names, so the backend owns resolution (`PresetManager`).
    [[nodiscard]] virtual std::expected<std::string, std::string>
    resolvePreset(std::string_view name) = 0;

    /// Point the engine at `presetPath`. Called **only** when the frame's scene
    /// index changes, so a 12-scene job pays 12 calls rather than 1800.
    [[nodiscard]] virtual std::expected<void, std::string>
    selectPreset(const std::string& presetPath) = 0;

    /// One GL frame at `width` x `height`, read back into `out` (resized, RGBA),
    /// which the caller reuses across frames.
    [[nodiscard]] virtual std::expected<void, std::string> renderFrame(u32 width, u32 height,
                                                                       std::vector<u8>& out) = 0;

    /// Bounded create/destroy cycles measuring this machine at this resolution.
    /// The spike's 31.4 ms is 320x180 and must not be reused for 1920x1080.
    [[nodiscard]] virtual FrameCalibration calibrate(u32 width, u32 height, u32 frames) = 0;
};

// ── 4. The executor ──

/// Owns one context, one `pm::Engine` and one surface for the process lifetime and
/// interleaves every job through them.
///
/// On the GUI thread because that is the only thread with a drawable — a
/// constraint, not a choice. A turn is one GL frame plus an atomic store;
/// demux, decode, mux and encode happen on the job's own threads.
class RenderExecutor : public QObject {
    Q_OBJECT

public:
    struct Config {
        u32 quantumFrames{kDefaultQuantumFrames};
        double throughputBudgetMs{kDefaultThroughputBudgetMs};
        u64 frameCap{kDefaultFrameCap};
        /// PCM frames per `pushChunkTo`. Also the granularity of the audio
        /// cursor; see @section The audio gate for the derivation.
        u32 audioChunkFrames{1024};
        /// Warm-up frames fed to projectM before the first timed frame, so a
        /// preset compile does not land in the mean.
        u32 warmupFrames{8};
    };

    /// `queue` and `backend` must outlive the executor. A null queue is a hard
    /// error: an executor with nowhere to report is the `SunoWorkspace` trap.
    RenderExecutor(RenderQueue* queue, RenderFrameBackend* backend, QObject* parent = nullptr);
    ~RenderExecutor() override;

    RenderExecutor(const RenderExecutor&) = delete;
    RenderExecutor& operator=(const RenderExecutor&) = delete;

    void setConfig(const Config& config);
    [[nodiscard]] const Config& config() const noexcept { return config_; }

    /// Branch on the platform verdict and, where it implies this class's topology,
    /// install the ceiling on the queue.
    ///
    /// Errors and installs nothing for `Unsupported` and `WorkerPerJob`: a worker
    /// owning a context is a different lifetime model, and claiming that topology
    /// while running one GUI-thread context would report progress nobody can
    /// deliver.
    std::expected<void, std::string> configureForVerdict(RenderThreadVerdict verdict);

    [[nodiscard]] ConcurrencyDecision decision() const noexcept { return decision_; }

    /// The `JobRunner` to hand `RenderQueue`. Returns promptly: it registers a
    /// slot and starts its pump thread; rendering happens later in `renderTurn()`.
    [[nodiscard]] JobRunner jobRunner();

    /// The `CancelHook` to install on the queue, so `RenderQueue::cancel` reaches
    /// an in-flight job rather than waiting for its next `reportProgress`.
    [[nodiscard]] CancelHook cancelHook();

    /// One event-loop turn: at most one quantum of GL frames. **Must be called on
    /// the GUI thread.** Returns the frames rendered, so a caller can watch a
    /// budget without reading private state.
    u32 renderTurn();

    /// Start driving `renderTurn` from a 0 ms timer. Idempotent.
    void start();
    /// Stop the timer. Does not cancel live jobs; call `cancelAll` for that.
    void stop();

    /// While true the quantum is 1 frame and every turn yields to the live
    /// visualizer. See @section Why not share the live engine.
    void setLiveVisualizerActive(bool active) noexcept;
    [[nodiscard]] bool liveVisualizerActive() const noexcept;

    /// Refuse every live job. Each reports `fail(Cancelled)`, so the queue files
    /// it as cancelled and does not retry it.
    void cancelAll();

    [[nodiscard]] std::size_t activeSlots() const noexcept;
    [[nodiscard]] bool isIdle() const noexcept { return activeSlots() == 0; }

    [[nodiscard]] double lastFrameMs() const noexcept { return lastFrameMs_; }

    /// Per-job GL cost, in objects created or destroyed. Zero by construction:
    /// `create()` and `destroy()` each run once, outside every job's lifetime.
    [[nodiscard]] u64 glObjectsCreatedPerJob() const noexcept { return 0; }

    /// Queue entries a job's `AudioQueue` needs: one quantum of video is
    /// `quantum * sampleRate / fps` PCM frames, plus a chunk in flight, plus a
    /// margin. `pushAll` writes both queues and returns `a && b`, and nothing
    /// drains a render job's `viz` queue, so a small queue refuses forever — see
    /// the .cpp's `drainUnreadVizQueue`.
    [[nodiscard]] static u32 audioQueueEntriesFor(u32 quantumFrames, u32 sampleRate, u32 fps);

private:
    /// One in-flight job. Everything expensive lives off the GUI thread, which
    /// touches `framesProduced` (one relaxed store per quantum) and
    /// `submitVideoFrame`.
    struct JobSlot;
    /// Pumps audio for one job: opens the decoder, starts the encoder, and pushes
    /// PCM as fast as the frame counter allows.
    void pumpLoop(JobSlot* slot);

    /// Is this job's audio caught up with the frames it is about to render?
    /// Pure arithmetic on two atomics -- see @section The audio gate.
    [[nodiscard]] static bool audioSatisfiesFrame(JobSlot& slot, u32 sampleRate, u32 fps,
                                                  u32 quantumFrames) noexcept;

    void beginPass();
    void renderSlot(std::size_t index, u32 frames);
    void finishSlot(std::size_t index);
    void retireSlot(std::size_t index, std::string reason);
    /// Call `RenderFrameBackend::create()` exactly once per process.
    ///
    /// The guard is the whole per-job-GL-cost claim: no job's lifetime may reach
    /// this call, or the measured +175 KiB/cycle for booting projectM returns.
    /// `glObjectCounter_` is the audit trail.
    [[nodiscard]] std::expected<void, std::string> ensureBackend();
    /// Stop and join the pump, stop the recorder, take the receipt. Blocking on
    /// the GUI thread: one encoder flush, tens of ms, once per job. A cancel
    /// cannot skip the trailer — the file exists and must be closed honestly —
    /// but it does not wait for the render.
    void teardownSlot(std::size_t index);

    [[nodiscard]] JobSlot* slotFor(const std::string& jobId) noexcept;

    RenderQueue* queue_;
    RenderFrameBackend* backend_;
    Config config_;
    ConcurrencyDecision decision_{};
    FrameInterleaver interleaver_{};
    /// One allocation per job, never reallocated: erasing destroys the JobSlot
    /// and the thread it joins, so a pump's raw JobSlot* is stable only while
    /// this holds.
    std::vector<std::unique_ptr<JobSlot>> slots_;
    QTimer* timer_{nullptr};
    bool started_{false};
    double lastFrameMs_{0.0};
    u64 glObjectCounter_{0};
};

} // namespace vc