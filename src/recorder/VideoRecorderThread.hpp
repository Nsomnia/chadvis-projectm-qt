/**
 * @file VideoRecorderThread.hpp
 * The encoding thread: consumes frames from FrameGrabber and samples from the
 * lock-free AudioQueue, feeds VideoRecorderFFmpeg. Lifetime owned by JThread;
 * stats are mutex-protected because they cross that boundary.
 */

#pragma once
#include <atomic>
#include <mutex>
#include <string_view>
#include <vector>
#include "FrameGrabber.hpp"
#include "VideoRecorderCore.hpp"
#include "VideoRecorderFFmpeg.hpp"
#include "util/JThread.hpp"

namespace vc {

class AudioQueue;

class VideoRecorderThread {
public:
    VideoRecorderThread(VideoRecorder& parent, const EncoderSettings& settings);
    ~VideoRecorderThread();

    /// Open the muxer, then start the encoding thread.
    ///
    /// Runs on the caller's thread: `ffmpeg_.init` consumes `assSubtitle`
    /// synchronously, and `thread_` is not constructed until after it returns, so
    /// nothing reaching the worker refers to the caller's buffer — only to the
    /// encoder's own copies, published by the thread creation.
    ///
    /// @param assSubtitle  See `VideoRecorder::start`.
    Result<void> start(std::string_view assSubtitle = {});
    void stop();

    /// Snapshot taken in stop(), because cleanup() resets the encoder's own flag to
    /// keep the instance reusable — and VideoRecorder::stop reads it after the
    /// worker is gone.
    bool writeFailed() const { return writeFailed_; }

    /// Snapshot taken in stop(), for the same reason; not folded into writeFailed()
    /// — see VideoRecorderFFmpeg::AudioResampleReport.
    VideoRecorderFFmpeg::AudioResampleReport audioResample() const {
        return audioResample_;
    }

    /// Test seam, forwarded to the encoder.
    void simulateResampleFailureForTesting(u32 frames) {
        ffmpeg_.simulateResampleFailureForTesting(frames);
    }

    /// Test seam, forwarded to the encoder: the refusal is injected at the write,
    /// so the classifying code runs.
    void simulateWriteFailureForTesting() {
        ffmpeg_.simulateWriteFailureForTesting();
    }

    // Data input
    void pushVideoFrame(GrabbedFrame frame);

    void setAudioQueue(AudioQueue* queue) {
        audioQueue_.store(queue, std::memory_order_release);
    }

    // Thread-safe stats access
    RecordingStats getStats() const;
    std::string getOutputPath() const { return actualOutputPath_; }

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    void threadLoop(StopToken stopToken);
    void updateStats(TimePoint startTime,
                     u64& lastFramesWritten,
                     TimePoint& lastUpdate,
                     bool isFinal = false);

    VideoRecorder& parent_;
    EncoderSettings settings_;
    std::string actualOutputPath_;

    JThread thread_;
    std::atomic<bool> shouldStop_{false};

    FrameGrabber frameGrabber_;
    VideoRecorderFFmpeg ffmpeg_;

    // Atomic because the queue may be attached before the worker starts or while
    // its encoding thread is already running.
    std::atomic<AudioQueue*> audioQueue_{nullptr};

    // Thread-safe stats
    mutable std::mutex statsMutex_;
    RecordingStats stats_;

    // Set in stop() from ffmpeg_, before cleanup() resets it. See writeFailed().
    bool writeFailed_{false};
    // Copied, not referenced: the encoder counters do not survive cleanup().
    VideoRecorderFFmpeg::AudioResampleReport audioResample_;
};

} // namespace vc
