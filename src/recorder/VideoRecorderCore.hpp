#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "EncoderSettings.hpp"
#include "VideoRecorderFFmpeg.hpp"
#include "util/Result.hpp"
#include "util/Signal.hpp"
#include "util/Types.hpp"

namespace vc {

class AudioQueue;
class VideoRecorderThread;

/// Why the recorder is in its current state.
enum class RecordingState {
  Stopped,     ///< Idle: initial state, and the rest state after stop().
  Starting,    ///< A worker is being brought up. Transient and synchronous.
  Recording,   ///< Reached only when the muxer opened and its header was written.
  Stopping,    ///< stop() was asked for.
  Finalizing,  ///< Draining encoders and writing the trailer.
  /// Nothing began: output, codec or header open failed. Holds no worker and is
  /// a legal state to start from, so one failure cannot brick the recorder.
  Error
};

struct RecordingStats {
  Duration elapsed{0};
  u64 framesWritten{0};
  u64 framesDropped{0};
  /// Frames the resampler refused, so the file itself has a gap — unlike
  /// framesDropped, which is the capture queue overflowing upstream of the
  /// encoder. Published by the one-second stats block and finalised by stop();
  /// assigning it only at stop made 0 indistinguishable from "not measured".
  u64 audioFramesDropped{0};
  u64 bytesWritten{0};
  f64 avgFps{0.0};
  f64 encodingFps{0.0};
  std::string currentFile;
};

/// Compose what `VideoRecorder::stop()` tells the user. Pure over (muxer damaged,
/// frames written, resampler cost); empty means a clean recording.
///
/// The wording distinction is load-bearing: "incomplete" means corruption, which
/// a resampler failure does not cause — the container and index stay valid and
/// the file decodes with gaps. Both problems, when both happened, are named in
/// one string in that order.
std::string composeStopReason(bool writeFailed, u64 framesWritten,
                              const VideoRecorderFFmpeg::AudioResampleReport& audio);

class VideoRecorder {
public:
  VideoRecorder();
  ~VideoRecorder();

  /// Begin a recording, optionally muxing a karaoke subtitle track.
  ///
  /// `assSubtitle` is a complete AdvancedSubStation Alpha document as built by
  /// `vc::LyricsExport::toAssDocument`; empty means no lyrics. Borrowed for the
  /// duration of this call only: forwarded to `VideoRecorderThread::start` and
  /// copied by `VideoRecorderFFmpeg::init`, both synchronous on the calling
  /// thread before the JThread exists. A bad document never fails the start —
  /// the track is dropped and the file records normally.
  Result<void> start(const EncoderSettings& settings,
                     std::string_view assSubtitle = {});
  Result<void> start(const fs::path& outputPath,
                     std::string_view assSubtitle = {});
  Result<void> stop();

  void submitVideoFrame(std::vector<u8>&& data, u32 width, u32 height, i64 timestamp);
  void submitVideoFrame(const u8* data, u32 width, u32 height, i64 timestamp);

  void setAudioQueue(AudioQueue* queue);

    /// Test seam: refusals are injected at the write, not declared as a flag.
    void simulateWriteFailureForTesting();

    /// Test seam, forwarded to the encoding worker.
    void simulateResampleFailureForTesting(u32 frames);

  RecordingState state() const { return state_; }
  bool isRecording() const { return state_ == RecordingState::Recording; }
  const RecordingStats& stats() const { return stats_; }
  RecordingStats getCurrentStats() const;
  const EncoderSettings& settings() const { return settings_; }

  Signal<RecordingState> stateChanged;
  Signal<const RecordingStats&> statsUpdated;
  Signal<std::string> error;

private:
  friend class VideoRecorderThread;

  std::atomic<RecordingState> state_{RecordingState::Stopped};
  // Keep the queue even before a worker exists; start() forwards it, so
  // attachment order does not matter.
  std::atomic<AudioQueue*> audioQueue_{nullptr};
  EncoderSettings settings_;
  RecordingStats stats_;
  std::unique_ptr<VideoRecorderThread> worker_;
};

}
