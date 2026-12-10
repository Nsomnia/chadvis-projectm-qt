#pragma once
#include "AudioQueue.hpp"
#include "Playlist.hpp"
#include "PcmFormat.hpp"
#include "core/ConfigData.hpp"
#include "util/Result.hpp"
#include "util/Types.hpp"
#include <QAudioBuffer>
#include <QAudioBufferOutput>
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QString>
#include <QTimer>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

/// Held only for its audioOutputsChanged() signal; see setupDeviceWatchers().
/// Forward-declared in the global namespace, where Qt declares it.
class QMediaDevices;

namespace vc {

class VisualizerAudioTap;

enum class PlaybackState { Stopped, Playing, Paused };

class AudioEngine : public QObject {
    Q_OBJECT

public:
    /// Sentinel device name meaning "let the platform choose". Part of the
    /// persisted contract, not a display label: AudioConfig::device defaults to
    /// it, and resolveOutputDevice() honours it alongside the empty string.
    static constexpr std::string_view kDefaultDeviceName = "default";

    explicit AudioEngine(fs::path sessionPath = {});
    ~AudioEngine() override;

    /// Builds the player/output graph and applies an audio configuration.
    ///
    /// nullopt reads Config::instance().audio(); the default exists because
    /// Application::init() calls init() with no argument, and until it forwards
    /// CONFIG.audio() explicitly this is the only route by which the [audio] table and the
    /// --audio-device/--audio-buffer/--audio-rate overrides reach the sink at all.
    ///
    /// Never fails on a bad device: a saved name whose device was unplugged must not stop
    /// the app starting, so the failure is logged, emitted on errorSignal() and reported in
    /// audioOutputStatus() while playback falls back to the system default.
    Result<void> init(std::optional<AudioConfig> config = std::nullopt);

    /// Re-applies a configuration to the live outputs and returns it as the engine's own
    /// state; call when a setting changes at runtime.
    ///
    /// Only the device is a hard requirement: Qt 6's QAudioOutput is a device+volume
    /// holder with no output-period or target-rate control (setBufferSize()/setSampleRate()
    /// went with the Qt 5 redesign), so bufferSize sizes the conversion window and
    /// sampleRate is validated against the device range and logged.
    Result<void> applyAudioConfig(const AudioConfig& config);

    /// The configuration currently applied to the outputs.
    [[nodiscard]] const AudioConfig& audioConfig() const { return audioConfig_; }

    /// Interleaved sample count converted per callback, i.e.
    /// pcm::conversionWindow(bufferSize). Atomic: written on the GUI thread, read by the
    /// sink callback thread and by the status text.
    [[nodiscard]] usize interleavedWindow() const {
        return scratchWindow_.load(std::memory_order_acquire);
    }

    /// Callbacks dropped for exceeding interleavedWindow(). Was an
    /// unmonitored silent `return` before. Written by the audio callback
    /// thread, so it is read atomically.
    [[nodiscard]] u64 oversizedBufferCount() const {
        return oversizedBufferCount_.load(std::memory_order_relaxed);
    }

    /// Callbacks dropped for an undecodable sample format. Used to be a silent
    /// pass-through of the previous buffer's samples. Same threading as above.
    [[nodiscard]] u64 formatErrorCount() const {
        return formatErrorCount_.load(std::memory_order_relaxed);
    }

    /// One line on what the output is actually running: device, conversion window,
    /// requested rate against the device range, and the rate the sink was observed to
    /// deliver -- the only honest answer to "what am I actually hearing", since the
    /// platform decides it.
    [[nodiscard]] QString audioOutputStatus() const { return outputStatus_; }

    /// One sink buffer through the conversion and reporting path.
    ///
    /// Public so a headless test can exercise the callback-thread contract with no device:
    /// on a multimedia build with only the native backend nothing delivers
    /// QAudioBufferOutput (T0322), so the path this class's threading rule protects would be
    /// untestable. Production calls it only from onAudioBufferReceived().
    void submitAudioBuffer(const QAudioBuffer& buffer) { processAudioBuffer(buffer); }

    void play();
    void pause();
    void stop();
    void togglePlayPause();
    void seek(Duration position);
    void setVolume(f32 volume);

    PlaybackState state() const { return state_; }
    Duration position() const;
    Duration duration() const;
    f32 volume() const { return volume_; }
    bool isPlaying() const { return state_ == PlaybackState::Playing; }

    Playlist& playlist() { return playlist_; }
    const Playlist& playlist() const { return playlist_; }

    AudioQueue& audioQueue() { return audioQueue_; }
    const AudioQueue& audioQueue() const { return audioQueue_; }

signals:
    void stateChanged(PlaybackState state);
    void positionChanged(Duration position);
    void durationChanged(Duration duration);
    void trackChanged();

    /// A human-readable failure, and the documented recovery signal: an EMPTY string means
    /// "the previous fault cleared", so one status line can render nothing when empty. No
    /// QML consumer existed before, which is how an unplugged device produced silence with
    /// no log, no signal and no UI.
    void errorSignal(const std::string& error);

    /// Emitted whenever audioOutputStatus() changes, including on the first
    /// sink buffer that reveals the rate actually being delivered.
    void audioOutputStatusChanged(QString status);

private slots:
    void onPlayerStateChanged(QMediaPlayer::PlaybackState state);
    void onPositionChanged(qint64 position);
    void onDurationChanged(qint64 duration);
    void onErrorOccurred(QMediaPlayer::Error error, const QString& errorString);
    void onAudioBufferReceived(const QAudioBuffer& buffer);
    void onPlaylistCurrentChanged(std::optional<usize> index);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onOutputDeviceChanged();
    void onAudioOutputsChanged();
    /// Drives the visualizer tap while the player is playing. The tick is the
    /// fallback only: the tap is cleared as soon as the media backend proves it
    /// delivers QAudioBufferOutput buffers, which is the supported path.
    void onVizTapTick();
    /// Drains postErrorSignal()'s mutex-guarded queue and emits errorSignal() on
    /// this object's thread. Parameterless so the cross-thread handoff carries
    /// no captured payload (T0328).
    void emitPendingErrors();

private:
    /// Quiescent period after the last playlist mutation before the session M3U is written:
    /// Playlist::changed fires once per added file, so writing per emission meant 200 full
    /// rewrites for a 200-file drop.
    static constexpr int kSessionSaveDebounceMs = 500;

    /// A misbehaving sink delivers a callback every ~20 ms, so reporting every dropped
    /// buffer would write 50 error lines a second. The first failure and every
    /// kConversionErrorReportInterval-th after it are reported; the counters stay exact.
    static constexpr u64 kConversionErrorReportInterval = 100;

    void setupConnections(QMediaPlayer* player, QAudioBufferOutput* bufferOutput);
    void setupDeviceWatchers();
    void loadCurrentTrack();
    void prepareNextTrack();
    void swapPlayers();
    void processAudioBuffer(const QAudioBuffer& buffer);
    void loadLastPlaylist();

    /// Re-applies audioConfig() to both outputs after a device-list change,
    /// reporting a vanished configured device instead of keeping it silently.
    void reapplyAfterDeviceListChange();

    /// Rebuilds outputStatus_ and emits audioOutputStatusChanged() if the text moved.
    ///
    /// GUI thread only: outputStatus_ is a QString and its assignment is a multi-word
    /// mutation, so building it while the callback thread runs is a torn read. The callback
    /// posts postStatusRefresh() instead.
    void refreshOutputStatus();

    /// Queues refreshOutputStatus() on this object's thread.
    void postStatusRefresh();

    /// Queues errorSignal(@p message) on this object's thread. The empty string
    /// is the documented "recovered" value, so this is the only route a
    /// callback-thread fault or recovery takes to a consumer.
    void postErrorSignal(std::string message);

    /// Records a conversion failure and, subject to kConversionErrorReportInterval, posts
    /// the report. Runs on the audio callback thread, so it writes only atomics: the log
    /// line and the signal are the queued half. @p count is the running total for that kind.
    void reportConversionFailure(const pcm::FormatError& error, u64 count, const char* kind);

    /// Writes the session M3U now. Only called by the debounce timer and by the
    /// destructor flush.
    void saveLastPlaylist();

    /// sessionPath_, or the default location when the engine was constructed
    /// without one.
    [[nodiscard]] fs::path sessionFilePath() const;

    std::unique_ptr<QMediaPlayer> player_;
    std::unique_ptr<QAudioOutput> audioOutput_;
    std::unique_ptr<QAudioBufferOutput> bufferOutput_;
    std::unique_ptr<QMediaPlayer> nextPlayer_;
    std::unique_ptr<QAudioOutput> nextAudioOutput_;
    std::unique_ptr<QAudioBufferOutput> nextBufferOutput_;
    /// Live QMediaDevices instance, only for its audioOutputsChanged() signal.
    /// Forward-declared so this header does not pull QMediaDevices in; ~AudioEngine() is out
    /// of line, where the unique_ptr deleter sees the complete type.
    std::unique_ptr<QMediaDevices> mediaDevices_;

    Playlist playlist_;
    fs::path sessionPath_;
    AudioQueue audioQueue_;

    /// Declared after audioQueue_ so it is destroyed before it: the tap holds a
    /// reference to the queue, and a decoder outliving its sink would push into
    /// freed memory during teardown.
    std::unique_ptr<VisualizerAudioTap> vizTap_;
    QTimer vizTapTimer_;

    /// Set by the first buffer the media backend actually delivers. That is the
    /// observation that decides whether the tap is needed at all.
    bool bufferOutputDelivered_{false};

    /// Debounces saveLastPlaylist(); restarted by every playlist change.
    QTimer sessionSaveTimer_;

    PlaybackState state_{PlaybackState::Stopped};
    f32 volume_{1.0f};
    bool autoPlayNext_{true};
    /// Armed by onMediaStatusChanged for the automatic EndOfMedia advance, so that one
    /// selection change resumes playback while a user skip or queue edit keeps a paused
    /// transport. Consumed by the first onPlaylistCurrentChanged after it is set.
    bool autoAdvance_{false};
    /// Conversion destination, allocated ONCE at pcm::kMaxInterleavedSamples and never
    /// resized. processAudioBuffer() runs on the callback thread and holds a span into it,
    /// so a resize() from applyAudioConfig() reallocated under that span -- a
    /// use-after-free (T0326). The spare capacity keeps the address stable for the engine's
    /// lifetime; only scratchWindow_ follows the configuration.
    std::vector<f32> scratchBuffer_;
    /// Samples of scratchBuffer_ the callback exposes this turn. Written by
    /// applyAudioConfig (release), read by the callback (acquire). Always
    /// <= scratchBuffer_.size(), which is the conversion hard ceiling.
    std::atomic<usize> scratchWindow_{0};

    AudioConfig audioConfig_{};

    /// Description of the device the outputs were last pointed at, and the rate
    /// range it reported. Empty/0 until a device has been resolved.
    QString deviceDescription_;
    int deviceMinRate_{0};
    int deviceMaxRate_{0};
    /// Rate the sink has actually delivered, learned from the first buffer; zero until one
    /// arrives, which is what makes it an observation and not a restatement. Written by the
    /// audio callback thread.
    std::atomic<int> observedSinkRate_{0};

    /// The rendered status line. GUI thread only -- see refreshOutputStatus().
    QString outputStatus_;

    /// postErrorSignal()'s payload, written on the audio callback thread and drained by
    /// emitPendingErrors() on this object's thread: a queued call carries no payload, so the
    /// strings wait here under a mutex instead of in a captured functor (T0328).
    std::mutex pendingErrorMutex_;
    std::vector<std::string> pendingErrors_;

    std::atomic<u64> oversizedBufferCount_{0};
    std::atomic<u64> formatErrorCount_{0};
    /// Set on a conversion failure, cleared by the next success that converts
    /// one. Gates the single empty-string recovery emission on errorSignal.
    /// Written on the audio callback thread.
    std::atomic<bool> conversionFaulted_{false};
};

} // namespace vc
