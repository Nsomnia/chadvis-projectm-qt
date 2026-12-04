/**
 * @file VideoRecorderFFmpeg.hpp
 * Direct libav* use: codecs, contexts, scaling, resampling, muxing.
 *
 * HW acceleration routes exist for NVENC, VAAPI, QSV and AMF, but the build
 * enables none of them: the encoder is resolved by name at runtime, so such a
 * path works only where the installed FFmpeg was built with it.
 */

#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>
#include "EncoderSettings.hpp"
#include "FFmpegUtils.hpp"
#include "FrameGrabber.hpp"
#include "util/Result.hpp"

extern "C" {
#include <libavutil/hwcontext.h>
}

namespace vc {

/// AVBufferRef owner for a hardware device context (CUDA, VAAPI, ...).
struct HWDeviceContextDeleter {
  void operator()(AVBufferRef* ctx) const {
    if (ctx) av_buffer_unref(&ctx);
  }
};
using HWDeviceContextPtr = std::unique_ptr<AVBufferRef, HWDeviceContextDeleter>;

/// AVBufferRef owner for a hardware frames context.
struct HWFramesContextDeleter {
  void operator()(AVBufferRef* ctx) const {
    if (ctx) av_buffer_unref(&ctx);
  }
};
using HWFramesContextPtr = std::unique_ptr<AVBufferRef, HWFramesContextDeleter>;

class VideoRecorderFFmpeg {
public:
  VideoRecorderFFmpeg();
  ~VideoRecorderFFmpeg();

  /// Open the output file and write its header.
  ///
  /// `assSubtitle` is a complete ASS document as built by
  /// `vc::LyricsExport::toAssDocument`; empty means no lyrics. The recorder only
  /// ever sees bytes here — format decisions belong to src/lyrics — and the view
  /// is not retained: the script is copied into the codec's extradata and every
  /// cue into `subtitle_` before returning.
  ///
  /// Attaching the track is best effort and never fails the recording. It needs a
  /// container carrying AV_CODEC_ID_ASS, a libavcodec with the `ass` encoder and
  /// at least one cue; the log names whichever is missing. Adding the stream
  /// unconditionally would make an MP4 recording fail outright, because
  /// libavformat's init_muxer refuses a codec the container has no tag for.
  Result<void> init(const EncoderSettings& settings,
                    std::string_view assSubtitle = {});
  void cleanup();

  std::string getOutputPath() const { return currentOutputPath_; }

  bool encodeVideo(const GrabbedFrame& frame, u64& bytesWritten);

  /// Which kind of "no audio came out" a batch hit; see encodeAudio.
  enum class AudioEncodeOutcome {
    /// At least one frame's packets all reached the file.
    Encoded,
    /// Nothing reached the file and nothing is wrong: empty batch, every frame
    /// dropped by the resampler, or the muxer already refused and encodeAudio
    /// short-circuited.
    NoProgress,
    /// The audio encoder itself refused a frame.
    Failed
  };

  /// Encode one batch of decoded audio, reporting which kind of nothing happened.
  ///
  /// A resampler that refused every frame leaves the file intact and audibly
  /// degraded (reported once, at stop(), in its own words); an encoder refusing a
  /// frame is a genuine fault. Collapsed into one `false`, a drop-only batch made
  /// the loop emit "Encoding error occurred" a hundred times a second and then
  /// told the user at stop() that the file was fine.
  ///
  /// @param inSampleRate  Capture rate from AudioQueue. Zero means the encoder's
  ///        own rate (non-device callers, tests). initAudioStream cannot know it—
  ///        the encoder opens before the first sample exists.
    AudioEncodeOutcome encodeAudio(std::vector<f32>& buffer, u32 channels,
                                   u64& bytesWritten,
                                   u32 inSampleRate = 0);
  /// Drain the resampler's tail into whole encoder frames, then flush both
  /// encoders. Once at stop(), after the worker is joined; without the drain the
  /// filter delay never becomes output and every converted recording ends short.
  void flush(u64& bytesWritten);

  /// Sticky once set: nothing repairs a hole, so every later packet goes into a
  /// file nobody should trust. `VideoRecorder::stop` reads this to refuse to
  /// report a plausible-looking success.
  bool writeFailed() const { return writeFailed_; }

  /// True exactly once, on the first damaging write failure, so the loop reports
  /// a single error instead of one per frame for the rest of the recording.
  bool reportWriteFailure();

  /// Test seam: refuse the muxer where the refusal happens.
  ///
  /// Injected as the return code handed to `writePacket`'s classifier, so the
  /// production handling — the Failed arm, the sticky flag, the stuck frame
  /// counter, the throttled log, stop() refusing to call it complete — is the
  /// code under test. `av_interleaved_write_frame` cannot be made to fail for
  /// real without a full filesystem, a descriptor closed behind AVIO's back, or
  /// an RLIMIT_FSIZE that would also trip the logger.
  ///
  /// `writesBeforeFailure` = 0 (the default) refuses the very next write: the
  /// ENOSPC-at-zero-bytes case, header out and first packet refused. One refusal,
  /// then the seam disarms — writeFailed_ already short-circuits everything after
  /// it, and a refused packet contributes no bytes, so a permanently refusing
  /// muxer would be unobservable.
  void simulateWriteFailureForTesting(u64 writesBeforeFailure = 0) {
    writesBeforeWriteFailure_.store(writesBeforeFailure, std::memory_order_release);
    writeFailureArmed_.store(true, std::memory_order_release);
  }

  /// What the resampler cost this recording. Deliberately not folded into
  /// `writeFailed()`: a muxer failure damages container, index and every stream,
  /// while a resampler failure damages one track's contents and the file still
  /// decodes, with gaps. Different severities, different words.
  struct AudioResampleReport {
    /// Audio frames swr_convert refused and which are therefore missing.
    u64 droppedFrames{0};
    /// Did any audio frame reach the file? False with a non-zero droppedFrames
    /// means an empty audio track — more severe than gaps in one.
    ///
    /// Counted separately (`audioFramesEncoded_`) rather than derived from
    /// audioFrameCount_, which is bumped *before* encoding and so reported mux
    /// losses as resampler drops.
    bool anyFrameWritten{false};
  };

  /// Read live by the encoding thread, and once more at finalisation.
  AudioResampleReport audioResampleReport() const {
    return AudioResampleReport{audioFramesDropped_.load(std::memory_order_acquire),
                               audioFramesEncoded_ > 0};
  }

  /// Test seam: samples handed to the audio encoder so far. One second of 44.1 kHz
  /// input must arrive as ~48 000 samples for a 48 kHz encoder, not 44 032 — the
  /// observable that says a device rate was converted rather than mislabelled.
  u64 encodedAudioSamplesForTesting() const { return audioFrameCount_; }

  /// Test seam: drop the next `frames` audio frames.
  ///
  /// Charged where the frame is formed, so the real counter, log throttle and
  /// stop() message all run. Not injected as swr_convert's return: one convert
  /// covers a batch while the report is in frames. A real failure cannot be
  /// provoked — swr_convert fails only on an impossible conversion, which is now
  /// a hard error at init.
  void simulateResampleFailureForTesting(u32 frames) {
    injectedResampleFailures_.store(frames, std::memory_order_release);
  }

  /// Test seam (T0102): fill the three hardware slots with device-independent
  /// stand-ins so the real cleanup() release path runs without a GPU. A software
  /// take after a HW take used to inherit these pointers.
  void installHardwareStateForTesting() {
    hwFrame_.reset(av_frame_alloc());
    hwFramesCtx_.reset(av_buffer_alloc(1));
    hwDeviceCtx_.reset(av_buffer_alloc(1));
  }

  /// Test seam (T0102): must be false after cleanup(), i.e. at every start.
  bool hardwareStateHeldForTesting() const {
    return hwFrame_ || hwFramesCtx_ || hwDeviceCtx_;
  }

private:
  Result<void> initVideoStream(const EncoderSettings& settings);
  Result<void> initAudioStream(const EncoderSettings& settings);

  /// Karaoke subtitle state, defined in the .cpp so this header never names a
  /// lyrics type: the recorder's whole relationship to ASS is "here are bytes".
  struct SubtitleTrack;
  void initSubtitleStream(std::string_view assDocument);
  void writeSubtitlePacketsUpTo(std::int64_t millisecond, u64& bytesWritten);
  bool writeSubtitlePacket(u64& bytesWritten);

  // Hardware acceleration initialization
  Result<void> initHWDevice(const EncoderSettings& settings);
  Result<void> initHWFrames(const EncoderSettings& settings);
  AVPixelFormat getHWPixelFormat(const EncoderSettings& settings) const;

  /// What one avcodec_send_frame plus its drain actually did.
  ///
  /// A bool lied here. `avcodec_receive_packet` returning AVERROR(EAGAIN) on the
  /// first call means the encoder is still *holding* the frame, which every codec
  /// with AV_CODEC_CAP_DELAY does for its first frames (libavcodec 63.1.102's
  /// native `aac` reports initial_padding = 1024 and emits nothing for send #0).
  /// "Every packet is in the file" was vacuously true for a frame that produced
  /// none, so `anyFrameWritten` was told yes by a frame that reached nothing.
  enum class FrameEncodeOutcome {
    /// The encoder is still holding the frame: no packet, nothing wrong.
    Deferred,
    /// At least one packet came out and every one is in the file.
    Written,
    /// Nothing this frame produced is known to be in the file.
    Lost,
  };

  /// Send one frame and write everything the encoder returns for it. Shared by
  /// both streams: the bodies differed only in codec context and time base, and
  /// had already drifted on the return value.
  FrameEncodeOutcome encodeOneFrame(AVCodecContext* codecCtx, AVStream* stream,
                                    AVFrame* frame, u64& bytesWritten);

  /// One resample of a whole batch into `frame`. Null `srcData` with zero
  /// `inFrames` is the flush, which is how the filter delay becomes output.
  int resampleIntoAudioFrame(AVFrame* frame, const f32* srcData, int inFrames);
  /// Scratch frame in the encoder's sample format with room for `samples`,
  /// reallocated only when a batch needs more room than the last.
  Result<void> ensureResampleScratch(int samples);
  /// Append `samples` from `frame` to pendingAudio_ in the encoder's format.
  void appendPending(const AVFrame* frame, int samples);
  /// Cut every whole encoder frame out of pendingAudio_ and send it. Shared by
  /// encodeAudio and the drained tail in flush(): plane layout, the test seam and
  /// the PTS counter are the same work, and a second copy would drift.
  AudioEncodeOutcome encodePendingAudioFrames(u64& bytesWritten);
  /// Charge one refused frame against the report and the throttled log. A refused
  /// batch and a dropped frame look identical to a user, so one place decides.
  void noteDroppedAudioFrame(const std::string& reason);
  /// Rebuild swrCtx_ for an input side of `inRate` at `inChannels`: once at init
  /// with the encoder's own rate (so a broken resampler fails immediately), and
  /// again from encodeAudio when a device batch arrives at another rate.
  Result<void> configureResampler(u32 inRate, int inChannels);
  /// Charge one frame against the test seam. True means drop it. Atomic: armed
  /// from the test's thread while the encoding thread is inside a batch.
  bool consumeInjectedResampleFailure() {
    if (injectedResampleFailures_.load(std::memory_order_acquire) == 0)
      return false;
    injectedResampleFailures_.fetch_sub(1, std::memory_order_acq_rel);
    return true;
  }
  /// Charge one write against the test seam. True means refuse it: the caller
  /// substitutes a muxer error for the real call. Atomic, for the same reason.
  bool consumeInjectedWriteFailure();
  /// Rescale a packet out of `sourceTimeBase` and hand it to the muxer.
  ///
  /// The base is a parameter because the stream does not know it: inferring
  /// "video if this is the video stream, else audio" silently sends a third
  /// stream's timestamps through the wrong base.
  bool writePacket(AVPacket* packet, AVStream* stream, AVRational sourceTimeBase,
                   u64& bytesWritten);

  /// Presentation time from capture time: GrabbedFrame::timestamp is microseconds
  /// off an unspecified monotonic origin and the codec base is {1, fps}, so the
  /// elapsed microseconds are rescaled into frame ticks. A dropped frame's
  /// successor still carries the real capture time, so the hole stays a gap
  /// instead of being renumbered away. Returns strictly increasing ticks.
  i64 presentationTimestampFor(i64 captureTimestampUs);

  // Muxing only: the output alias closes pb and frees. A demuxer context must use
  // AVFormatContextInPtr.
  AVFormatContextOutPtr formatCtx_;
  AVCodecContextPtr videoCodecCtx_;
  AVCodecContextPtr audioCodecCtx_;
  AVStream* videoStream_{nullptr};
  AVStream* audioStream_{nullptr};

  /// Null unless a subtitle track was requested *and* attached. Its AVStream
  /// belongs to formatCtx_; only the codec context and cue bodies are ours.
  std::unique_ptr<SubtitleTrack> subtitle_;

  /// True between a successful avformat_write_header and cleanup(). Gates a late
  /// subtitle packet, av_write_trailer and flush(): a context that failed at
  /// avio_open has no pb, and one that failed at write_header has a pb but no
  /// header. cleanup() used to finalise both anyway.
  bool headerWritten_{false};

  /// Sticky; see writeFailed(). Reset only by cleanup(). Atomic because it is
  /// read from the GUI thread (VideoRecorder::stop, after the join) and written
  /// under the test seam while the encoding thread is inside encodeVideo.
  std::atomic<bool> writeFailed_{false};
  /// Cleared by reportWriteFailure() so exactly one caller reports it. The refusal
  /// log inside writePacket instead counts occurrences (writeFailures_), because
  /// latching this would suppress it for the whole recording.
  bool writeFailureReported_{false};

  /// Audio frames the resampler refused. Atomic for the same reason writeFailed_
  /// is. Reset by cleanup(), so the report is snapshotted before it runs. Read
  /// live by the stats block too: a count published only at teardown cannot be
  /// told apart from "none dropped".
  std::atomic<u64> audioFramesDropped_{0};
  /// Audio frames that produced at least one packet *and* whose packets all
  /// reached the file — unlike audioFrameCount_, which also counts frames a
  /// delaying encoder is still holding. Encoding thread only.
  u64 audioFramesEncoded_{0};
  /// Remaining resample failures the test seam will simulate. Zero in production.
  std::atomic<u32> injectedResampleFailures_{0};
  /// Writes the test seam allows before refusing one, and whether it is armed.
  std::atomic<u64> writesBeforeWriteFailure_{0};
  std::atomic<bool> writeFailureArmed_{false};
  /// Refused writes so far, for the throttled log — distinct from
  /// writeFailureReported_, which is the one-shot report to the caller.
  u64 writeFailures_{0};

  // Hardware acceleration contexts
  HWDeviceContextPtr hwDeviceCtx_;
  HWFramesContextPtr hwFramesCtx_;
  AVPixelFormat swPixelFormat_{AV_PIX_FMT_YUV420P};

  SwsContextPtr swsCtx_;
  /// Source size swsCtx_ was built for. A window dragged to another display
  /// changes the grabbed frame's dimensions mid-recording; a scaler keyed on the
  /// first frame then strides by the old width while srcLinesize reports the new
  /// one — sheared rows, not a visible error.
  u32 swsSrcWidth_{0};
  u32 swsSrcHeight_{0};
  SwrContextPtr swrCtx_;

  /// The input side swrCtx_ was built for. Zero until the first
  /// configureResampler, so "built for this rate yet?" needs no second flag.
  u32 swrInRate_{0};
  u32 swrInChannels_{0};
  /// Resampler output scratch in the encoder's format, sized from
  /// swr_get_out_samples.
  AVFramePtr swrOut_;
  /// Resampled audio not yet forming a whole encoder frame, one buffer per plane
  /// (one, holding interleaved samples, for a packed format). At a rate ratio a
  /// convert rarely lands on a multiple of frameSize, so the remainder waits.
  std::vector<std::vector<u8>> pendingAudio_;

  AVFramePtr videoFrame_;
  AVFramePtr hwFrame_;         // Hardware frame for encoding
  AVFramePtr audioFrame_;
  AVPacketPtr packet_;

  std::mutex mutex_;

  // ── Presentation timeline ──
  // The first frame with a real capture time anchors the origin at PTS 0, so the
  // file never starts at a steady_clock reading (microseconds since boot) handed
  // to a muxer as a start time.
  bool haveVideoOrigin_{false};
  i64 videoOriginUs_{0};
  // Previous *timestamped* frame, so an un-timestamped arrival steps by the last
  // observed real cadence instead of a hardcoded tick.
  bool havePreviousCaptureUs_{false};
  i64 previousCaptureUs_{0};
  i64 lastVideoStepUs_{0};
  // Last PTS handed to the encoder, as the strict floor for the next one.
  i64 lastVideoPts_{-1};
  // One-shot diagnostic: a frame reached the encoder with no capture time.
  bool warnedMissingCaptureTime_{false};

  /// Seed for `audioFrame_->pts`: audio packets land on the audio clock, not on a
  /// counter that would interleave them with the video. Advances for every frame
  /// the *encoder accepted*, so it cannot answer anyFrameWritten.
  u64 audioFrameCount_{0};

  int fileLockFd_{-1};
  std::string currentOutputPath_;
};

} // namespace vc
