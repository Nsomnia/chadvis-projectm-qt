#pragma once
#include <QObject>
#include <QtQml/qqml.h>
#include <string>
#include "QmlSingletonBridge.hpp"
#include "recorder/VideoRecorderCore.hpp"
#include "util/JThread.hpp"

namespace vc {
class LyricsSync;
class VideoRecorder;
class VisualizerWindow;
}

namespace qml_bridge {

class RecordingBridge : public QObject,
                        public QmlSingletonBridge<RecordingBridge> {

// The CRTP mixin constructs this singleton via its private
// constructor; grant only the exact instantiation access.
friend class QmlSingletonBridge<RecordingBridge>;
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool isRecording READ isRecording NOTIFY recordingStateChanged)
    Q_PROPERTY(QString recordingTime READ recordingTime NOTIFY statsChanged)
    Q_PROPERTY(int framesWritten READ framesWritten NOTIFY statsChanged)
    Q_PROPERTY(QString fileSize READ fileSize NOTIFY statsChanged)
    Q_PROPERTY(QString encodeFps READ encodeFps NOTIFY statsChanged)
    Q_PROPERTY(int bufferHealth READ bufferHealth NOTIFY statsChanged)
    // No SettingsBridge equivalent: keep it config-backed and recording-owned so
    // RecordingPanel can bind it without a new settings surface.
    Q_PROPERTY(QString videoCodec READ videoCodec WRITE setVideoCodec NOTIFY videoCodecChanged)

    // ── Karaoke burn-in (optional post-pass over a finished file) ──
    // Five properties describe one state machine: is a pass running, what will it
    // read, what will it write, and if not, why not. An optional dependency shown
    // only as a greyed-out button is indistinguishable from a broken one. The "why
    // not" is ONE property, so the panel cannot render contradictory states, and it
    // carries the no-libavfilter reason verbatim — hence no separate "unavailable".
    // All five describe the default job (last recording + its sidecar), and
    // burnInSubtitles() resolves through the same function.
    Q_PROPERTY(bool burnInRunning READ burnInRunning NOTIFY burnInStateChanged)
    Q_PROPERTY(QString burnInInputFile READ burnInInputFile NOTIFY burnInStateChanged)
    Q_PROPERTY(QString burnInSubtitleFile READ burnInSubtitleFile NOTIFY burnInStateChanged)
    Q_PROPERTY(QString burnInOutputFile READ burnInOutputFile NOTIFY burnInStateChanged)
    Q_PROPERTY(QString burnInBlockedReason READ burnInBlockedReason NOTIFY burnInStateChanged)

public:
    explicit RecordingBridge(QObject* parent = nullptr);
    static void setRecorder(vc::VideoRecorder* recorder);
    static void setVisualizer(vc::VisualizerWindow* visualizer);
    static void setLyricsSync(vc::LyricsSync* sync);

    bool isRecording() const;
    QString currentFile() const;
    QString recordingTime() const;
    int framesWritten() const;
    QString fileSize() const;
    QString encodeFps() const;
    int bufferHealth() const;
    QString videoCodec() const;
    void setVideoCodec(const QString& codec);

    /// Why this build cannot burn in, or empty. Not a Q_PROPERTY:
    /// `burnInBlockedReason` already carries it verbatim on such a build.
    QString burnInUnavailableReason() const;
    bool burnInRunning() const;
    QString burnInInputFile() const;
    QString burnInSubtitleFile() const;
    QString burnInOutputFile() const;
    /// Empty when the pass can run, otherwise the one sentence to put on screen.
    QString burnInBlockedReason() const;

public slots:
    Q_INVOKABLE void startRecording(const QString& outputPath = {});
    Q_INVOKABLE void stopRecording();
    /// Re-notify the burn-in properties without changing anything. The blocked
    /// reason is derived from the filesystem, which QML cannot observe, so the
    /// panel calls this after writing the sidecar through LyricsBridge.
    Q_INVOKABLE void refreshBurnInState();
    /// Burn the karaoke subtitles into a finished recording, writing a new file.
    /// Empty `inputPath` means "the last recording", as in startRecording.
    /// Returns void and reports through `burnInFinished` / `recordingError`: the
    /// pass is async (a full re-encode takes minutes), so a bool would only report
    /// that the job was accepted.
    Q_INVOKABLE void burnInSubtitles(const QString& inputPath = {});

signals:
    void recordingStateChanged();
    void statsChanged();
    void videoCodecChanged();
    void recordingError(const QString& message);
    void burnInStateChanged();
    /// The burned copy is complete and written to `outputPath`.
    void burnInFinished(const QString& outputPath);

private:
    void connectRecorderSignals();
    void onStateChanged(vc::RecordingState state);
    void onStatsUpdated(const vc::RecordingStats& stats);
    void onError(const std::string& msg);

    /// The karaoke subtitle document for the recording about to start, or empty.
    /// Private on purpose: nothing in QML should choose or inspect one (see the
    /// call site in the .cpp for why this layer owns the decision).
    std::string karaokeDocument() const;

    /// Post-pass worker; an instance member so the destructor can join it, which is
    /// what makes the captured `this` safe. No stop token: a pass in flight at
    /// shutdown is waited out rather than left half-written. A slow quit is
    /// recoverable; a truncated output that looks like a render is not.
    vc::JThread burnInWorker_;

    /// Static because it describes the recorder's post-pass, and the singleton
    /// policy is NewInstancePerCall: a per-instance flag could answer for one
    /// instance while the worker finishes on another. Same for s_recorder etc.
    static bool s_burnInRunning;

    static vc::VideoRecorder* s_recorder;
    static vc::VisualizerWindow* s_visualizer;
    static vc::LyricsSync* s_lyricsSync;
    vc::RecordingStats cachedStats_;
};

} // namespace qml_bridge
