#pragma once
/**
 * @file AudioFileDecoder.hpp
 * Headless media file -> interleaved f32 PCM, for offline render.
 *
 * Files, not devices: no GUI, no audio device, no network, and no logging — every
 * failure is a returned value, and the log level is the caller's business.
 *
 * Pull API, not a producer, because AudioQueue::pushAll writes to *both* viz and
 * rec queues and returns `a && b`, and nothing yet drains `rec`: a decoder that
 * pushed internally would fail for a reason it cannot see. `pushInternal` also
 * stops at the first refused frame, and for a renderer a dropped frame is a
 * permanent A/V desync — so "queue full" must be the caller's decision, since it
 * is the only party that can drain. `nextChunk()` therefore does one unit of real
 * work or returns EndOfStream, with no internal loop to spin and no timeout.
 *
 * Exactness, measured against FFmpeg 9.0.2 (libavcodec/libavformat 63.1.102,
 * libswresample 7.1.102) and asserted exactly by the tests:
 *
 *  1. s16 -> flt at 1:1 is bit-exact: 16384 -> 0.5f, -32768 -> -1.0f, 32767 ->
 *     0.999969482421875f. Both steps are power-of-two scalings, exact for all
 *     65536 inputs.
 *  2. libswresample's default mono->stereo rematrix is **-3 dB, not unity**: a mono
 *     DC of 0.5f arrives as 0.353553385f (0.5 * 1/sqrt(2)). AudioQueue duplicates
 *     mono at unity, so the resampler gets an explicit unity matrix; measured, that
 *     restores bit-exact 0.5f with L == R.
 *  2a. The same default is wrong the other way for a mono sink: correlated stereo
 *     0.5f arrives 3 dB *louder* at 0.70710677f. RenderJob permits
 *     audioChannels == 1, so an explicit (0.5, 0.5) average is used (0.5f for
 *     L == R, 0.375f for 0.5/0.25).
 *  3. A fully drained resample yields exactly av_rescale(inFrames, outRate, inRate)
 *     output frames (4000 in: 8k->48k = 24000, 8k->44.1k = 22050, 16k->48k =
 *     12000). No residual latency once swr is drained, so output length is
 *     predictable from input length and two rates.
 *
 * `AVCodecContext::frame_size` is 0 for `pcm_s16le` (measured, and legal: "the
 * codec decides") and nothing here reads it. The loop is driven by
 * `AVFrame::nb_samples` and buffers come from `swr_get_out_samples()`. An encoder
 * must refuse `frame_size <= 0` (see VideoRecorderFFmpeg::initAudioStream); a
 * decoder has no such constraint. Channel layout must be read from `extended_data`,
 * never `data[0]`, since a planar codec (FLAC, most AAC) has one pointer per plane.
 *
 * For WAV `pcm_s16le`, `ch_layout` reports AV_CHANNEL_ORDER_UNSPEC with mask 0
 * while `nb_channels` is right. libswresample works from `nb_channels` and the
 * stereo DC round-trips bit-exactly, so no repair is applied on purpose.
 *
 * Truncation is not reliably detectable. A WAV cut mid-`data` gives a clean
 * AVERROR_EOF, one libavformat ERROR log line, and a rewritten duration on both
 * AVFormatContext and AVStream (61125 us for a header declaring 4000 frames at
 * 8 kHz — exactly the 489 frames it decoded). Every corruption tried — cut
 * mid-payload, cut into the header, a 0x7FFFFFFF data chunk, no payload — read as
 * clean EOF. `outcome()` reports `Truncated` only on evidence: a non-EOF demuxer
 * stop code, or a decoded duration more than `kDurationSlackSeconds` short of the
 * declared one. The raw signals stay public so a caller holding a trustworthy
 * duration can decide for itself.
 */

#include "util/Types.hpp"

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc {

class AudioQueue;

/// Why a decode could not start, or stopped. Named so callers can branch on the
/// class of failure and tests can assert the kind rather than a message.
enum class DecodeErrorKind : u8 {
    /// `nextChunk()`/`pushChunkTo()` before a successful `open()`. Not a decode
    /// failure, so `outcome()` stays put.
    NotOpen,
    /// Unusable output rate/channels/chunk size, checked before any file is
    /// touched so it cannot be blamed on the input.
    InvalidOutputSpec,
    /// `avformat_open_input` refused the path: missing, unreadable, or not media.
    OpenFailed,
    /// `avformat_find_stream_info` could not identify the container.
    StreamInfoFailed,
    /// The container has no audio stream (video file, image, subtitle track).
    NoAudioStream,
    /// The stream's codec id has no decoder in this build.
    NoDecoder,
    /// The stream declared no channel count or no sample rate.
    UnusableStreamParameters,
    /// The stream opened and decoded to zero frames. Its own kind because the
    /// alternative — `EndOfStream` on the first call with `outcome() == Complete`
    /// — lets a caller render a zero-length video and call it a success. Measured
    /// on a WAV with a valid header and no payload.
    EmptyAudioStream,
    /// `avcodec_open2` refused the decoder.
    DecoderOpenFailed,
    /// The resampler could not be configured or initialised, or `swr_convert`
    /// failed. `VideoRecorderFFmpeg` used to discard these returns and then
    /// dereference the context.
    ResamplerFailed,
    /// `avcodec_send_packet`/`avcodec_receive_frame` failed, or the demuxer
    /// stopped for a reason other than end-of-file.
    DecodeFailed,
};

/// Stable identifier for an error kind, for logs and test assertions.
[[nodiscard]] std::string_view decodeErrorKindName(DecodeErrorKind kind) noexcept;

/// A decode failure, with the reason and libav's own words.
struct DecodeError {
    DecodeErrorKind kind{DecodeErrorKind::NotOpen};
    /// Never empty, and carries `av_strerror`'s text when `avCode` is non-zero:
    /// "DecodeFailed" alone is not a diagnosis.
    std::string message;
    /// The raw AVERROR, or 0 when the failure did not come from libav.
    int avCode{0};

    [[nodiscard]] std::string describe() const;
};

/// How the stream ended.
enum class DecodeOutcome : u8 {
    /// Nothing opened yet, or `close()` was called.
    NotStarted,
    /// More audio may come.
    Streaming,
    /// Clean end-of-file, nothing contradicting the declared duration.
    Complete,
    /// Ended early on evidence: a non-EOF demuxer stop code, or a decoded duration
    /// more than `kDurationSlackSeconds` short. A truncated WAV is *not* here — it
    /// reports `Complete`, because libavformat re-estimated the duration.
    Truncated,
    /// A hard failure; `lastError()` says which.
    Failed,
};

[[nodiscard]] std::string_view decodeOutcomeName(DecodeOutcome outcome) noexcept;

/// What one `nextChunk()` produced, so "ended" and "failed" cannot share a return
/// value with each other or with "a chunk of zero frames".
enum class ChunkStatus : u8 {
    /// `out` was filled.
    Ready,
    /// The stream ended. `outcome()` says how.
    EndOfStream,
};

/// One block of decoded, resampled, interleaved f32 PCM.
///
/// Reused across calls: `nextChunk()` overwrites it, so keep a copy if you need the
/// samples later. One scratch buffer, no per-chunk copy, deliberately.
struct PcmChunk {
    /// Interleaved, `channels` samples per frame.
    std::vector<f32> samples;
    u32 channels{0};
    u32 sampleRate{0};

    [[nodiscard]] u32 frameCount() const noexcept {
        return channels > 0 ? static_cast<u32>(samples.size()) / channels : 0u;
    }
    [[nodiscard]] std::span<const f32> interleaved() const noexcept {
        return {samples.data(), samples.size()};
    }
    void clear() noexcept {
        samples.clear();
        channels = 0;
        sampleRate = 0;
    }
};

/// Exact frame accounting for one `AudioQueue` hand-off.
///
/// Both queues are reported separately: `pushAll` returns `a && b`, which cannot
/// say which queue lost what, and a render worker cares. Counts come from the
/// queue's own drop counters, so they are exact despite the bool.
struct QueuePush {
    u32 frames{0};
    u32 framesDroppedByVisualizer{0};
    u32 framesDroppedByRecorder{0};
    /// `pushAll`'s own verdict: true only when *both* queues took every frame.
    bool acceptedByBothQueues{false};

    [[nodiscard]] u32 framesAcceptedByVisualizer() const noexcept {
        return frames - framesDroppedByVisualizer;
    }
    [[nodiscard]] u32 framesAcceptedByRecorder() const noexcept {
        return frames - framesDroppedByRecorder;
    }
    [[nodiscard]] bool lossless() const noexcept {
        return framesDroppedByVisualizer == 0 && framesDroppedByRecorder == 0;
    }
};

/// Blocking file -> PCM decoder. See the header note for the measurements behind
/// its behaviour.
///
/// The render worker's shape: open, then loop { drain the queue when it is high,
/// nextChunk(), pushAll }. Never loop without draining — a refused push is a
/// desync, not a retry.
///
/// Not thread-safe: one decoder belongs to one thread, the same contract
/// `VideoRecorderFFmpeg` has.
class AudioFileDecoder {
public:
    /// The PCM shape handed out. Channels cap at 2 because `AudioFrame` is
    /// stereo-only, so a wider sink could not reach a consumer intact.
    struct OutputSpec {
        u32 sampleRate{48000};
        u32 channels{2};
        /// Upper bound on frames per chunk, not a size: rate conversion leaves
        /// leftovers that are carried internally. 4096 is 85 ms at 48 kHz — small
        /// enough for responsive backpressure, large enough that overhead is noise.
        u32 chunkFrames{4096};
    };

    static constexpr u32 kMaxChannels = 2;
    static constexpr u32 kMinSampleRate = 1000;
    static constexpr u32 kMaxSampleRate = 384000;
    static constexpr u32 kMaxChunkFrames = 1u << 20;

    /// How far short of the declared duration the decoded audio may fall before
    /// `outcome()` says `Truncated`. Lossy codecs are approximate — AAC's
    /// `initial_padding` (1024 samples, ~21 ms at 48 kHz) and MP3's encoder delay —
    /// so zero tolerance would flag every MP3/AAC render. 50 ms clears both.
    static constexpr f64 kDurationSlackSeconds = 0.05;

    /// Deliberately not `= {}`: a default argument cannot read the enclosing
    /// class's default member initialisers ([class.mem]), so this is two
    /// overloads, one delegating.
    AudioFileDecoder();
    explicit AudioFileDecoder(OutputSpec spec);
    ~AudioFileDecoder();

    AudioFileDecoder(const AudioFileDecoder&) = delete;
    AudioFileDecoder& operator=(const AudioFileDecoder&) = delete;
    AudioFileDecoder(AudioFileDecoder&&) noexcept;
    AudioFileDecoder& operator=(AudioFileDecoder&&) noexcept;

    /// Open `path` and prepare its first audio stream. Re-opening closes the
    /// previous file first, so two demuxers are never live on one object.
    [[nodiscard]] std::expected<void, DecodeError> open(const fs::path& path);

    /// Release every libav resource and reset counters. Idempotent, safe when
    /// never opened.
    void close() noexcept;

    /// Move the cursor to `seconds` (nearest keyframe at or before it).
    ///
    /// `framesDecoded()`/`positionSeconds()` then report the request, not the
    /// keyframe, so "where in the file am I" means what was asked. The error is
    /// bounded by the codec's packet/granule size (tens of ms for AAC, one frame
    /// for PCM) — fine for a visualizer tap, not for sample-exact seeking.
    ///
    /// Like `nextChunk()`, not before `open()`. A negative or non-finite target is
    /// rejected untouched. A refused seek leaves `outcome() == Failed`: the
    /// demuxer's position is unspecified and continuing would decode the wrong
    /// place.
    [[nodiscard]] std::expected<void, DecodeError> seekTo(f64 seconds);

    [[nodiscard]] bool isOpen() const noexcept;

    /// Decode the next chunk into `out`.
    ///
    /// `EndOfStream` once exhausted, at which point `outcome()` is final. An error
    /// means the stream is unusable, `outcome()` is `Failed`, and `out` is cleared
    /// rather than left holding a partial block.
    ///
    /// Blocks on the file only, never on a consumer: one unit of real work or done.
    [[nodiscard]] std::expected<ChunkStatus, DecodeError> nextChunk(PcmChunk& out);

    /// `nextChunk()` then `AudioQueue::pushAll`, reading the queue's drop counters
    /// back for exact accounting.
    ///
    /// Loss is reported, not repaired: a dropped frame is a desync, so the caller
    /// must drain and retry — impossible if the loss is invisible.
    [[nodiscard]] std::expected<QueuePush, DecodeError> pushChunkTo(AudioQueue& queue);

    [[nodiscard]] const OutputSpec& spec() const noexcept;
    [[nodiscard]] u32 sampleRate() const noexcept;
    [[nodiscard]] u32 channels() const noexcept;
    [[nodiscard]] u32 chunkFrames() const noexcept;

    /// Output frames resampled so far — counted at resample time, not handout, so
    /// it reads "how far into the file am I" without stalling on a consumer.
    [[nodiscard]] u64 framesDecoded() const noexcept;

    /// `framesDecoded()` at the output rate; exactly comparable with
    /// `declaredDurationSeconds()` for a lossless source.
    [[nodiscard]] f64 positionSeconds() const noexcept;

    /// Duration of the audio stream, or -1 when it declares none. Not
    /// `AVFormatContext::duration`: that is the longest track, so it would flag
    /// every file whose picture outlasts its sound. The container value is only a
    /// fallback.
    ///
    /// libavformat may have re-estimated it from the bytes it could read, which is
    /// what makes it unreliable as a truncation signal — see the header note.
    [[nodiscard]] f64 declaredDurationSeconds() const noexcept;

    /// `AVFormatContext::duration`, or -1: a receipt wants the whole-file figure.
    [[nodiscard]] f64 containerDurationSeconds() const noexcept;

    /// The code `av_read_frame` returned when the stream stopped. 0 means still
    /// running; `AVERROR_EOF` is a clean end.
    [[nodiscard]] int demuxerStopCode() const noexcept;

    /// The decoder's name, or empty before a successful `open()`.
    [[nodiscard]] std::string_view codecName() const noexcept;

    /// The path handed to `open()`, or empty.
    [[nodiscard]] const std::string& sourcePath() const noexcept;

    [[nodiscard]] DecodeOutcome outcome() const noexcept;

    /// The last failure, sticky. Meaningful when `outcome()` is `Failed` or a call
    /// returned an error.
    [[nodiscard]] const DecodeError& lastError() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vc
