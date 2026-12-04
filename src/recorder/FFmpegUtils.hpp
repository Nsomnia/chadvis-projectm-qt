#pragma once

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}

#include <memory>
#include <string>

namespace vc {

// RAII deleters for FFmpeg types.
struct AVFrameDeleter { void operator()(AVFrame* f) const { if (f) av_frame_free(&f); } };
struct AVPacketDeleter { void operator()(AVPacket* p) const { if (p) av_packet_free(&p); } };
struct AVCodecContextDeleter { void operator()(AVCodecContext* c) const { if (c) avcodec_free_context(&c); } };
struct SwsContextDeleter { void operator()(SwsContext* s) const { if (s) sws_freeContext(s); } };
struct SwrContextDeleter { void operator()(SwrContext* s) const { if (s) swr_free(&s); } };

// ── AVFormatContext: two deleters, not one ──
// Input and output contexts need different teardown, and a single deleter that
// read `c->oformat->flags` crashed the moment a demuxer context reached it
// (`oformat` is set only by a muxer). The split lives in the pointer types, so
// handing a reader to the writer is a compile error rather than a segfault.
//
//   input  — avformat_close_input() runs the demuxer's read_close, frees the
//            context, then closes the AVIOContext it opened. free_context()
//            would leak that AVIOContext, and close_input() is meaningless on a
//            context we allocated (no iformat, no owned pb).
//   output — avformat_free_context() never touches `pb`; the caller owns it
//            while muxing, so the deleter closes it first.
//
// The opt-out is AVFMT_FLAG_CUSTOM_IO ("caller supplied a custom AVIOContext,
// don't avio_close() it") — a field of the context, always readable. oformat
// flags describe the muxer and say nothing about pb ownership, so the old check
// missed the case that matters (caller-owned pb on a muxer without
// AVFMT_NOFILE, e.g. the image2 pattern).
inline void closeOwnedAVIOContext(AVFormatContext* c) {
    if (c->pb && !(c->flags & AVFMT_FLAG_CUSTOM_IO)) {
        avio_closep(&c->pb);
    }
}

struct AVFormatContextOutDeleter {
    void operator()(AVFormatContext* c) const {
        if (!c) return;
        closeOwnedAVIOContext(c); // must precede the free: c->pb dies with c
        avformat_free_context(c);
    }
};

struct AVFormatContextInDeleter {
    void operator()(AVFormatContext* c) const {
        // By-value parameter, so nulling our own copy *is* the contract.
        if (c) avformat_close_input(&c);
    }
};

// Unique pointer aliases
using AVFramePtr = std::unique_ptr<AVFrame, AVFrameDeleter>;
using AVPacketPtr = std::unique_ptr<AVPacket, AVPacketDeleter>;
using AVCodecContextPtr = std::unique_ptr<AVCodecContext, AVCodecContextDeleter>;
// Output: avformat_alloc_output_context2()/alloc_context(). Closes a caller-owned
// pb, then frees.
using AVFormatContextOutPtr = std::unique_ptr<AVFormatContext, AVFormatContextOutDeleter>;
// Input: avformat_open_input() only. There is deliberately no alias fitting both.
using AVFormatContextInPtr = std::unique_ptr<AVFormatContext, AVFormatContextInDeleter>;
using SwsContextPtr = std::unique_ptr<SwsContext, SwsContextDeleter>;
using SwrContextPtr = std::unique_ptr<SwrContext, SwrContextDeleter>;

/// What one `av_interleaved_write_frame` return code means. Free and pure
/// because the classification *is* the behaviour worth testing: provoking these
/// from a real muxer needs a full filesystem.
enum class WriteOutcome {
  /// >= 0. The packet is in the file.
  Written,
  /// AVERROR(EAGAIN): the interleave buffer is full, the packet was NOT written,
  /// but nothing is damaged. Treating this as failure marks healthy recordings
  /// broken under load.
  Backpressure,
  /// Anything else (ENOSPC, EIO, EINVAL). Accepted packets are interleaved with
  /// holes: the container opens, plays to the break and stops, which is worse
  /// than a failed recording because it looks like a good one.
  Failed
};

/// Classify an `av_interleaved_write_frame` return code.
constexpr WriteOutcome classifyWriteResult(const int result) {
  return result >= 0 ? WriteOutcome::Written
                     : (result == AVERROR(EAGAIN) ? WriteOutcome::Backpressure
                                                  : WriteOutcome::Failed);
}

// Helper for error messages
inline std::string ffmpegError(int err) {
    char buf[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(err, buf, sizeof(buf));
    return buf;
}

} // namespace vc
