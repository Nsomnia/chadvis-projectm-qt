#pragma once
// SunoWorkspace.hpp - the LOCAL half of a creation session: authored text, region
// edits, and render submission to the batch pipeline.
//
// What survives is what has a real producer: prompt/tags/model (authored locally,
// persisted), regions, lyrics text, and render submission (a real RenderJob into a
// real RenderQueue, with every progress/completion/failure signal translated from a
// queue event that happened). The six signals that had no emitter, and the members
// nothing ever wrote, are deleted rather than stubbed - a signal emitted from a
// timer to look wired is the defect that put this class on the backlog.
//
// Render is real but cannot complete on this machine: `RenderExecutor::jobRunner()`
// fails a job it cannot start when no `RenderFrameBackend` exists (there is none in
// the tree), so the honest outcome is `FailedPermanent` with that reason, reported
// in the same turn as the submit. `renderCompleted` is emitted only from a queue
// `RenderState::Completed`; it goes live the moment a backend exists, with no edit
// here. Nothing here fabricates a frame, a tick or a percentage.
//
// RenderJob owns the render parameters, not this class: it already describes
// karaoke mode, container/codec and `expectedFrames`, and `RenderJob.hpp`'s rule is
// "the first schema wins forever". A parallel set of knobs here is the drift it
// warns about. Hence `startRender` takes the job the caller built.
//
// `startGeneration` refuses always, for three reasons: SunoClient has no generation
// method, GENERATE/COWRITE_LYRICS are referenced by nothing, and whether generation
// is ever wired is a human decision (the /api/c/check provider is uncaptured). It
// records authored state - real local state, persisted - and returns a named
// refusal; it emits nothing.
//
// There is no `errorOccurred`: one broadcast string fanned into every consumer is
// the recorded cause of a real bug here (a blocked notification route cleared the
// library spinner). Every refusal in this class is a return value the caller either
// reads or deliberately ignores.

#include "recorder/RenderJob.hpp"
#include "recorder/RenderQueue.hpp"
#include "util/Types.hpp"

#include <QObject>
#include <QString>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc::suno {

/// Why a request was refused. Named so a caller can branch and a test can assert.
enum class WorkspaceRefusalKind : u8 {
    /// No `RenderQueue` attached.
    NoQueueAttached = 0,
    /// `RenderJob::validate()` refused it, or it was a duplicate.
    JobRejected = 1,
    /// One job at a time, and one is live.
    RenderAlreadyActive = 2,
    /// Generation is not wired, and wiring it is not an engineer's decision.
    GenerationUnavailable = 3,
};

[[nodiscard]] std::string_view workspaceRefusalKindName(WorkspaceRefusalKind kind) noexcept;

struct WorkspaceRefusal {
    WorkspaceRefusalKind kind{WorkspaceRefusalKind::NoQueueAttached};
    /// The offending thing, spelled the way its owner spells it ("render queue",
    /// or `JobError::field`), so no second name is invented for one subject.
    std::string subject;
    /// Never empty.
    std::string message;

    [[nodiscard]] std::string describe() const;
};

/// A trimmed region of a clip, for a mashup or an edit. The one piece of creation
/// state with no server round trip: authored locally, persisted, fully round-tripped
/// by save/load.
struct ClipRegion {
    std::string clipId;
    double startSeconds{0.0};
    double endSeconds{0.0};
    std::string label;
};

/// Local workspace state for one creation session. Every field is written by
/// something in this file and read by `saveWorkspace` or a getter.
struct WorkspaceState {
    std::string currentPrompt;
    std::string currentTags;
    std::string currentModel{"chirp-v3.5"};
    bool makeInstrumental{false};

    std::vector<ClipRegion> regions;
    std::string lyricsText;

    /// The last refusal or render-failure reason, empty after success. Set from one
    /// place per path, which is what makes it readable by QML, which cannot see a
    /// return value.
    std::string lastError;
};

/// Local song-creation state plus render submission. Renders nothing itself and
/// owns no clock: `RenderExecutor` produces frames, `RenderQueue` produces verdicts,
/// and this class translates both into local state a user can see.
class SunoWorkspace : public QObject {
    Q_OBJECT

public:
    explicit SunoWorkspace(QObject* parent = nullptr);
    ~SunoWorkspace() override;

    SunoWorkspace(const SunoWorkspace&) = delete;
    SunoWorkspace& operator=(const SunoWorkspace&) = delete;

    /// Inject the queue. Not owned, and must outlive this object. Injected because
    /// the queue owns the runner, the batch array and the concurrency ceiling, and
    /// two queues would mean two batches and two progress answers.
    void setQueue(RenderQueue* queue) noexcept;
    [[nodiscard]] RenderQueue* queue() const noexcept { return queue_; }

    /// Record an authored prompt and refuse to generate: always returns
    /// `GenerationUnavailable`. The prompt, tags, instrumental flag and model are
    /// stored first because `saveWorkspace` persists them; no signal is emitted.
    std::expected<void, WorkspaceRefusal> startGeneration(const std::string& prompt,
                                                          const std::string& tags,
                                                          bool makeInstrumental,
                                                          const std::string& model);

    /// Ignores a region whose `startS >= endS`, and logs it: an inverted range adds
    /// a row to a mashup timeline no render can use.
    void addRegion(const std::string& clipId, double startS, double endS,
                   const std::string& label = {});
    /// Removes and notifies when the index exists - the notification is the point,
    /// since every other mutation here announces itself.
    void removeRegion(size_t index);
    /// No-op and silent on an already-empty list: a `regionsChanged` for an
    /// identical list is noise a model would have to diff away.
    void clearRegions();
    [[nodiscard]] std::span<const ClipRegion> regions() const;

    void setLyricsText(const std::string& text);
    [[nodiscard]] std::string_view lyricsText() const noexcept { return state_.lyricsText; }

    /// Submit `job` to the attached queue and report what the queue decided.
    ///
    /// Returns before the render finishes (`RenderQueue::enqueue` pumps, so the job
    /// is in flight) and the outcome arrives as `renderCompleted`/`renderFailed`. A
    /// job the queue rejects after admitting this object is reported as
    /// `renderFailed`, because a render was genuinely attempted.
    ///
    /// Takes the job by value: the queue may destroy its own copy the instant the
    /// handout returns, so nothing here may borrow from it afterwards.
    std::expected<void, WorkspaceRefusal> startRender(RenderJob job);

    /// Ask the queue to cancel the live render; false when nothing is live. A
    /// request, not a verdict - the worker's report is ground truth.
    bool cancelRender();

    [[nodiscard]] bool isRendering() const noexcept { return activeRenderId_.has_value(); }
    /// Empty unless a render is live.
    [[nodiscard]] std::optional<std::string_view> activeRenderJobId() const noexcept {
        if (!activeRenderId_.has_value()) return std::nullopt;
        return std::string_view(*activeRenderId_);
    }
    /// 0..100, or -1 when no denominator is known (the
    /// `RenderResult::progressPercent` convention: "0% of nothing" and "0% of a lot"
    /// are different claims). Reset to -1 by every `startRender`.
    [[nodiscard]] int renderProgressPercent() const noexcept { return lastRenderPercent_; }

    [[nodiscard]] const WorkspaceState& state() const noexcept { return state_; }

    /// `std::expected`, not `vc::Result` (the tree prefers the standard monadic
    /// type, and `operator bool` keeps old call sites compiling). The error is a
    /// message string: a file-open failure has no taxonomy worth the ceremony.
    std::expected<void, std::string> saveWorkspace(const fs::path& path);
    /// Absent and corrupt are distinct errors, so "nothing was saved" never reads
    /// as "it failed to load".
    std::expected<void, std::string> loadWorkspace(const fs::path& path);

signals:
    void regionAdded(const ClipRegion& region);
    void regionRemoved(size_t index);
    void regionsCleared();
    void lyrics_changed(const std::string& text);

    /// The job id, which is what a receipt, a cancel and a progress report key on.
    void renderStarted(const std::string& jobId);
    /// `percent` is 0..100 or -1 for unknown, in the queue's own integer unit (not
    /// an f32 fraction - two conventions for one bar is how a bar starts lying).
    /// `stage` is always `renderStateName`, never a fabricated description.
    void renderProgress(int percent, const std::string& stage);
    void renderCompleted(const fs::path& outputPath);
    void renderFailed(const std::string& error);

private slots:
    /// Translation point for every render verdict. Ignores job ids this class did
    /// not submit: the queue is shared with the batch GUI.
    void onQueueStateChanged(const QString& jobId, int state, int percent);

private:
    /// Publish a percentage, never backwards, passing -1 through. The queue's
    /// monotonicity is per-Item while this guard is per-object across a
    /// submit/cancel/submit cycle.
    void publishProgress(int percent, const std::string& stage);

    /// Settle a live render as failed: clear the id, record the reason, emit.
    void settleFailed(std::string reason);

    /// The queue's own note for `jobId`, or empty. `RenderQueue::job()` is gone
    /// after a settle, so the batch array is the only surviving copy.
    [[nodiscard]] std::string queuedNote(const std::string& jobId) const;

    WorkspaceState state_;
    std::string workspaceId_;
    RenderQueue* queue_{nullptr};

    /// The live job, and the single source of truth for "is rendering", so
    /// `isRendering()` cannot get stuck: an id exists only between `startRender` and
    /// a terminal state, and every terminal state reaches `onQueueStateChanged`
    /// because `RenderQueue::cancel` settles a queued job rather than erasing it.
    std::optional<std::string> activeRenderId_;
    /// Kept so `renderCompleted` can name the file after the queue forgot the job.
    fs::path activeRenderOutput_;
    /// The job's denominator. 0 means unknown; `RenderQueue::enqueue` emits a
    /// literal 0 at admission instead of asking `RenderResult::progressPercent()`.
    u64 activeRenderExpectedFrames_{0};
    /// -1 = unknown.
    int lastRenderPercent_{-1};
};

} // namespace vc::suno
