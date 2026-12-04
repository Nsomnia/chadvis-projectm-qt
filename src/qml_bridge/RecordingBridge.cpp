#include "RecordingBridge.hpp"
#include <QString>
#include <utility>
#include "BuildConfig.hpp"
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "lyrics/LyricsData.hpp"
#include "lyrics/LyricsSync.hpp"
#include "recorder/SubtitleBurnIn.hpp"
#include "recorder/VideoRecorderCore.hpp"
#include "util/FileUtils.hpp"
#include "visualizer/VisualizerWindow.hpp"

namespace qml_bridge {

vc::VideoRecorder* RecordingBridge::s_recorder = nullptr;
vc::VisualizerWindow* RecordingBridge::s_visualizer = nullptr;
vc::LyricsSync* RecordingBridge::s_lyricsSync = nullptr;
bool RecordingBridge::s_burnInRunning = false;

namespace {

/// One burn-in job: the three files and why it may not run. Resolved once, so the
/// properties QML reads and burnInSubtitles() can never disagree.
struct BurnInJob {
    fs::path input;
    fs::path subtitle;
    fs::path output;
    QString blockedReason;

    [[nodiscard]] bool ready() const { return blockedReason.isEmpty(); }
};

/// Resolve the one job this bridge can offer: `inputPath`, or the last recording
/// when empty. The subtitle and output are deliberately not caller-chosen — the
/// panel must not be able to promise one pair of files and run another.
BurnInJob describeBurnIn(const QString& currentFilePath, const QString& inputPath = {}) {
    BurnInJob job;

    // Empty means "the last recording" (the same convention startRecording's
    // outputPath uses), so QML never has to thread a path back for a file it just
    // made.
    job.input = inputPath.isEmpty() ? fs::path(currentFilePath.toStdString())
                                    : fs::path(inputPath.toStdString());

    // Derived only from an input that exists, so a getter never answers ".ass" or
    // "-burned" for a recording that was never made.
    // Resolved BEFORE the availability gate on purpose: the sidecar is worth
    // writing on a build that cannot burn it in (the MKV muxer takes it as a soft
    // track), and "unsupported" alone tells the user nothing about the files.
    if (!job.input.empty()) {
        // "song-burned.mp4", not a counter: the name says what produced it and
        // makes an overwrite impossible without aiming elsewhere, which is what
        // burnInSubtitles() refuses to do silently.
        job.output = job.input;
        job.output.replace_extension();
        job.output += "-burned";
        job.output += job.input.extension();

        // Read off disk, not regenerated from live lyrics: that keeps the pass
        // re-runnable after the user moved on, and an edit to the .ass becomes the
        // thing that changes the next render. Beside the recording, per the existing
        // sidecar convention (SunoDownloader derives .srt/.txt the same way).
        job.subtitle = job.input.replace_extension(".ass");
    }

#if CHADVIS_HAS_AVFILTER
    if (const std::string unavailable = vc::burnInUnavailableReason(); !unavailable.empty()) {
        job.blockedReason = QString::fromStdString(unavailable);
        return job;
    }
#else
    job.blockedReason = kBurnInUnavailable;
    return job;
#endif

    if (job.input.empty()) {
        job.blockedReason =
                QStringLiteral("Record something first \u2014 burn-in runs on a finished file.");
        return job;
    }
    if (!fs::exists(job.input)) {
        job.blockedReason = QStringLiteral("No such recording: %1")
                                    .arg(QString::fromStdString(job.input.string()));
        return job;
    }

    // Sidecar first, output second: with both true, the missing file is the one
    // the user can actually do something about.
    if (!fs::exists(job.subtitle)) {
        job.blockedReason = QStringLiteral("No karaoke subtitles beside the recording: %1")
                                    .arg(QString::fromStdString(job.subtitle.string()));
        return job;
    }
    if (fs::exists(job.output)) {
        job.blockedReason = QStringLiteral("%1 already exists, and burn-in will not overwrite "
                                           "it \u2014 delete it first or rename the output.")
                                    .arg(QString::fromStdString(job.output.string()));
        return job;
    }
    return job;
}

} // namespace

RecordingBridge::RecordingBridge(QObject* parent) : QObject(parent) {
    setInstance(this);
    if (s_recorder) {
        connectRecorderSignals();
        cachedStats_ = s_recorder->stats();
    }
}

void RecordingBridge::setRecorder(vc::VideoRecorder* recorder) {
    s_recorder = recorder;
    if (auto* bridge = instance()) {
        bridge->connectRecorderSignals();
        if (s_recorder) {
            bridge->cachedStats_ = s_recorder->stats();
        }
    }
}

void RecordingBridge::setVisualizer(vc::VisualizerWindow* visualizer) {
    s_visualizer = visualizer;
}

void RecordingBridge::setLyricsSync(vc::LyricsSync* sync) {
    // Raw pointer, deliberately not a QPointer: Application owns the LyricsSync
    // and outlives every bridge, and LyricsBridge stores its own the same way.
    s_lyricsSync = sync;
}

void RecordingBridge::connectRecorderSignals()
{
    auto* bridge = instance();
    if (!s_recorder || !bridge) {
        return;
    }

    s_recorder->stateChanged.connect([s = bridge](vc::RecordingState state) {
        QMetaObject::invokeMethod(s, [s, state] {
            if (s) {
                s->onStateChanged(state);
            }
        }, Qt::QueuedConnection);
    });
    s_recorder->statsUpdated.connect([s = bridge](const vc::RecordingStats& stats) {
        const auto snapshot = stats;
        QMetaObject::invokeMethod(s, [s, snapshot] {
            if (s) {
                s->onStatsUpdated(snapshot);
            }
        }, Qt::QueuedConnection);
    });
    s_recorder->error.connect([s = bridge](const std::string& msg) {
        const auto message = QString::fromStdString(msg);
        QMetaObject::invokeMethod(s, [s, message] {
            if (s) {
                s->onError(message.toStdString());
            }
        }, Qt::QueuedConnection);
    });
}

bool RecordingBridge::isRecording() const { return s_recorder ? s_recorder->isRecording() : false; }
QString RecordingBridge::currentFile() const
{
    if (s_recorder) {
        return QString::fromStdString(s_recorder->stats().currentFile);
    }
    return QString::fromStdString(cachedStats_.currentFile);
}

QString RecordingBridge::recordingTime() const { return vc::file::formatDurationQString(cachedStats_.elapsed.count()); }
int RecordingBridge::framesWritten() const { return static_cast<int>(cachedStats_.framesWritten); }
QString RecordingBridge::fileSize() const { return vc::file::humanSizeQString(cachedStats_.bytesWritten); }
QString RecordingBridge::encodeFps() const { return QString::number(cachedStats_.encodingFps, 'f', 1); }
int RecordingBridge::bufferHealth() const
{
    const auto totalFrames = cachedStats_.framesWritten + cachedStats_.framesDropped;
    if (!s_recorder || !s_recorder->isRecording() || totalFrames == 0) {
        return 100;
    }
    return static_cast<int>((100 * cachedStats_.framesWritten) / totalFrames);
}

QString RecordingBridge::videoCodec() const
{
    return QString::fromStdString(vc::Config::instance().recording().video.codec);
}

void RecordingBridge::setVideoCodec(const QString& codec)
{
    if (codec.isEmpty() || codec == videoCodec())
        return;

    vc::Config::instance().recordingMut().video.codec = codec.toStdString();
    emit videoCodecChanged();
}

void RecordingBridge::startRecording(const QString& outputPath)
{
    if (!s_recorder) {
        emit recordingError(QStringLiteral("Recording backend is not available"));
        return;
    }

    // Pixels come from the visualizer's own GL context, so an off-screen canvas
    // records frozen frames — the "looks like it worked" failure. The transport bar
    // offers Record from any view, so this refuses out loud.
    if (s_visualizer && !s_visualizer->isExposed()) {
        emit recordingError(QStringLiteral(
                "The visualizer is not on screen. Open the Video tab, then record."));
        return;
    }

    auto settings = vc::EncoderSettings::fromConfig();
    if (!outputPath.isEmpty()) {
        const auto requestedPath = vc::fs::path(outputPath.toStdString());
        if (auto container = vc::EncoderSettings::containerFromPath(requestedPath)) {
            settings.container = *container;
        }
        settings.outputPath = vc::EncoderSettings::outputPathForContainer(
            requestedPath, settings.container);
    }

    if (s_visualizer) {
        s_visualizer->setRecordingSize(settings.video.width, settings.video.height);
    }

    // Where the karaoke document comes from, and why here: this bridge owns the
    // recorder and the LyricsSync and is the only production caller of
    // VideoRecorder::start, so it is the one place that can hand over a document
    // without a second start path. Application never calls start(); making the
    // recorder read LyricsSync would widen the one deliberate include edge
    // (splitAssStream) and break "here are some bytes".
    // Read on the GUI thread, where LyricsSync's only writer runs (SunoController);
    // LyricsSync is lock-free single-threaded state (LyricsSync.hpp).
    // `subtitle` is a std::string, so it owns its bytes for the whole call; the
    // view's only reader is ffmpeg_.init, synchronous on this thread.
    const std::string subtitle = karaokeDocument();

    const auto result = s_recorder->start(settings, subtitle);
    if (!result) {
        LOG_ERROR("RecordingBridge: startRecording failed: {}", result.error().message);
        emit recordingError(QString::fromStdString(result.error().message));
        return;
    }

    // Encoder first, then renderer-side FBO/PBO capture. VisualizerWindow defers
    // the request until its window is exposed, so one QML action starts both.
    if (s_visualizer) {
        s_visualizer->startRecording();
    } else {
        LOG_WARN("RecordingBridge: recording started without a visualizer window");
    }
}

std::string RecordingBridge::karaokeDocument() const
{
    // Mirrors LyricsBridge::assDocument: Application only creates the LyricsSync
    // on the non-headless path, so null is a real state.
    if (!s_lyricsSync || !s_lyricsSync->hasLyrics()) {
        return {};
    }
    // Header-only documents cannot occur here (hasLyrics() is !lyrics_.empty()), so
    // the muxer gets cues or the empty string, never a document to refuse.
    return vc::LyricsExport::toAssDocument(s_lyricsSync->getLyrics());
}

void RecordingBridge::stopRecording()
{
    // Stop capture before finalization so no new frame is submitted while the
    // encoder is draining and closing its queues.
    if (s_visualizer) {
        s_visualizer->stopRecording();
    }
    if (!s_recorder) {
        return;
    }

    const auto result = s_recorder->stop();
    if (!result) {
        LOG_ERROR("RecordingBridge: stopRecording failed: {}", result.error().message);
        emit recordingError(QString::fromStdString(result.error().message));
    }
}

// ── Karaoke burn-in: the described state ─────────────────────────────────────

// No `burnInSupported` getter: without libavfilter the unsupported reason *is* the
// blocked reason, so a boolean would be a weaker second answer.
QString RecordingBridge::burnInUnavailableReason() const {
#if CHADVIS_HAS_AVFILTER
    return QString::fromStdString(vc::burnInUnavailableReason());
#else
    return kBurnInUnavailable;
#endif
}

bool RecordingBridge::burnInRunning() const { return s_burnInRunning; }

QString RecordingBridge::burnInInputFile() const {
    return QString::fromStdString(describeBurnIn(currentFile()).input.string());
}

QString RecordingBridge::burnInSubtitleFile() const {
    return QString::fromStdString(describeBurnIn(currentFile()).subtitle.string());
}

QString RecordingBridge::burnInOutputFile() const {
    return QString::fromStdString(describeBurnIn(currentFile()).output.string());
}

QString RecordingBridge::burnInBlockedReason() const {
    return describeBurnIn(currentFile()).blockedReason;
}

void RecordingBridge::refreshBurnInState() { emit burnInStateChanged(); }

// ── Karaoke burn-in: the pass ───────────────────────────────────────────────

void RecordingBridge::burnInSubtitles(const QString& inputPath) {
    const BurnInJob job = describeBurnIn(currentFile(), inputPath);

#if !CHADVIS_HAS_AVFILTER
    // Same gate describeBurnIn already reported, so the click cannot do
    // something the caption did not promise.
    Q_UNUSED(job)
    emit recordingError(kBurnInUnavailable);
#else
    if (!job.ready()) {
        emit recordingError(job.blockedReason);
        return;
    }
    if (s_burnInRunning) {
        emit recordingError(QStringLiteral("A burn-in is already running."));
        return;
    }

    vc::BurnInOptions options;
    options.inputVideo = job.input;
    options.subtitleFile = job.subtitle;
    options.outputVideo = job.output;
    // videoCodec stays empty: that means "re-encode with the input's own codec",
    // which is what a visual-only edit should do. crf comes from the same config
    // the recording used, so the pass adds no quality knob the panel lacks.
    // fontsDir stays empty too: the face comes from the document's [V4+ Styles]
    // row, so the workflow is "edit the .ass, run it again".
    options.crf = static_cast<int>(vc::Config::instance().recording().video.crf);

    s_burnInRunning = true;
    emit burnInStateChanged();

    // Off the GUI thread: a full re-encode takes minutes and would freeze the
    // window. BurnInOptions is captured by value and owns its paths, so nothing
    // borrowed crosses the boundary; the outcome returns via the same queued
    // invokeMethod the recorder's signals use, so every signal is on the GUI thread.
    burnInWorker_ = vc::JThread([this, options = std::move(options)]() {
        const auto result = vc::burnInSubtitles(options);
        const bool ok = result.isOk();
        const std::string message = ok ? std::string{} : result.error().message;
        const std::string output = options.outputVideo.string();

        QMetaObject::invokeMethod(
                this,
                [this, ok, message, output] {
                    s_burnInRunning = false;
                    if (ok) {
                        LOG_INFO("RecordingBridge: burned subtitles into {}", output);
                        emit burnInFinished(QString::fromStdString(output));
                    } else {
                        LOG_ERROR("RecordingBridge: burn-in failed: {}", message);
                        emit recordingError(QString::fromStdString(message));
                    }
                    emit burnInStateChanged();
                },
                Qt::QueuedConnection);
    });
#endif
}

void RecordingBridge::onStateChanged(vc::RecordingState state)
{
    if (s_recorder) {
        cachedStats_ = s_recorder->stats();
    }
    Q_UNUSED(state)
    emit recordingStateChanged();
    emit statsChanged();
}

void RecordingBridge::onStatsUpdated(const vc::RecordingStats& stats)
{
    cachedStats_ = stats;
    emit statsChanged();
    emit recordingStateChanged();
}

void RecordingBridge::onError(const std::string& msg)
{
    emit recordingError(QString::fromStdString(msg));
}

} // namespace qml_bridge
