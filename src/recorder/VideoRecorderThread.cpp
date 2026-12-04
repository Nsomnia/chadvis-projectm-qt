// Version: 1.1.0
// Last Edited: 2026-03-29 12:00:00
// Description: Video recorder thread implementation with lock-free queue

#include "VideoRecorderThread.hpp"
#include "audio/AudioQueue.hpp"
#include "core/Logger.hpp"

namespace vc {

VideoRecorderThread::VideoRecorderThread(VideoRecorder& parent,
                                         const EncoderSettings& settings)
    : parent_(parent), settings_(settings) {}

VideoRecorderThread::~VideoRecorderThread() {
    stop();
}

Result<void> VideoRecorderThread::start(std::string_view assSubtitle) {
    frameGrabber_.start();
    // Synchronous on the caller's thread; the borrowed view dies here. Everything the
    // encoding thread later reads about the subtitle track is ffmpeg_'s own copy,
    // published by the JThread construction below.
    if (auto res = ffmpeg_.init(settings_, assSubtitle); !res) {
        LOG_ERROR("Failed to initialize FFmpeg: {}", res.error().message);
        // Returned and emitted: the return is what lets VideoRecorder::start refuse
        // to enter Recording. The emit alone left the caller with a success it had to
        // disbelieve — a live timer, no file, no error.
        parent_.error.emitSignal(res.error().message);
        return res;
    }
    
    actualOutputPath_ = ffmpeg_.getOutputPath();
    
    // Reset stats atomically
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        stats_ = RecordingStats{};
        stats_.currentFile = actualOutputPath_;
    }
    
    // The capture is `this` and nothing else. A string_view must never appear
    // here: this lambda outlives the caller's buffer by construction, and the
    // document has already been copied into ffmpeg_ anyway.
    thread_ = JThread([this](StopToken st) { threadLoop(st); });
    LOG_INFO("Recording thread started: {}", settings_.outputPath.string());
    return Result<void>::ok();
}

void VideoRecorderThread::stop() {
    shouldStop_ = true;
    frameGrabber_.stop();
    thread_.request_stop();
    if (thread_.joinable())
        thread_.join();

    // Final flush
    u64 bytes = 0;
    ffmpeg_.flush(bytes);

    // Read before cleanup(), which resets the counters for reuse. These two facts
    // decide whether stop() reports a finished, damaged, or audio-degraded recording;
    // snapshotted once so stats and log cannot disagree.
    writeFailed_ = ffmpeg_.writeFailed();
    audioResample_ = ffmpeg_.audioResampleReport();

    // Update final stats
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        stats_.bytesWritten += bytes;
        // Final value of a counter updateStats() published every second. Assigned only
        // here once, it was unreadable during the recording: a polling bridge saw 0,
        // then a jump to N at teardown.
        stats_.audioFramesDropped = audioResample_.droppedFrames;
    }

    ffmpeg_.cleanup();
    if (writeFailed_) {
        LOG_ERROR("Recording stopped with an incomplete file: the muxer refused "
                  "at least one packet");
    } else if (audioResample_.droppedFrames > 0) {
        // Not LOG_ERROR: the file is complete and decodes. This is a degraded
        // track, and saying so in the log is the point -- the old code said it
        // once per frame and never said how many.
        LOG_WARN("Recording stopped with degraded audio: {} frames were left "
                 "out of the audio track", audioResample_.droppedFrames);
    } else {
        LOG_INFO("Recording thread stopped");
    }
}

void VideoRecorderThread::pushVideoFrame(GrabbedFrame frame) {
    frameGrabber_.pushFrame(std::move(frame));
}

RecordingStats VideoRecorderThread::getStats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return stats_;
}

void VideoRecorderThread::threadLoop(StopToken stopToken) {
    LOG_DEBUG("Encoding thread started");
    auto startTime = std::chrono::steady_clock::now();
    auto lastStatsUpdate = startTime;
    u64 lastFramesWritten = 0;
    
    while (!stopToken.stop_requested()) {
        GrabbedFrame frame;
        bool hasVideo = frameGrabber_.getNextFrame(frame, 10);

        // A damaging write failure is terminal, and the loop decides that here: the
        // encoder has no authority over it, and stopping production is not undoing
        // what was written. The file cannot be repaired (holes interleave with the
        // accepted packets), so stop lengthening it and say so once, with the reason.
        if (ffmpeg_.reportWriteFailure()) {
            parent_.error.emitSignal(
                "Recording failed while writing to disk -- the file is "
                "incomplete (the most common cause is a full volume)");
            break;
        }

        u64 bytesWritten = 0;
        bool hadError = false;

        if (hasVideo) {
            if (ffmpeg_.encodeVideo(frame, bytesWritten)) {
                std::lock_guard<std::mutex> lock(statsMutex_);
                ++stats_.framesWritten;
                stats_.bytesWritten += bytesWritten;
            } else {
                hadError = true;
                LOG_WARN("Failed to encode video frame");
        }
    }

    // Pop audio from lock-free queue (no mutex).  Load the pointer once so an
    // attach-before/after-worker transition is race-free for this iteration.
    if (AudioQueue* queue = audioQueue_.load(std::memory_order_acquire)) {
        static constexpr usize AUDIO_BATCH_SIZE = 4096;
        alignas(64) float audioBatch[AUDIO_BATCH_SIZE * 2];
        u32 popped = queue->popRecBatch(audioBatch, AUDIO_BATCH_SIZE);
        if (popped > 0) {
            std::vector<f32> audioBuffer(audioBatch, audioBatch + popped * 2);
            // Only the encoder itself is an error here: a batch the resampler refused
            // is reported once, at stop(), and reporting it here told the user the
            // recording broke ~100 times a second and then contradicted it.
            // The queue's rate, not the configured one — a 44.1 kHz sink recorded as
            // 48 kHz plays ~8.8% fast. Zero means the encoder's rate.
            const auto outcome =
                ffmpeg_.encodeAudio(audioBuffer, 2, bytesWritten,
                                    queue->sampleRate());
            if (outcome == VideoRecorderFFmpeg::AudioEncodeOutcome::Failed) {
                hadError = true;
                LOG_WARN("Failed to encode audio samples");
            } else {
                std::lock_guard<std::mutex> statsLock(statsMutex_);
                stats_.bytesWritten += bytesWritten;
            }
        }
    }

    // Update dropped frames count
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            stats_.framesDropped = frameGrabber_.droppedFrames();
        }

        // Stop condition: requested stop AND queues empty
        if (shouldStop_ && !hasVideo && !frameGrabber_.hasFrames()) {
            break;
        }

        // Stats update every second
        auto now = std::chrono::steady_clock::now();
        if (now - lastStatsUpdate >= std::chrono::seconds(1)) {
            updateStats(startTime, lastFramesWritten, lastStatsUpdate);
            lastStatsUpdate = now;
        }
        
        // Emit error signal if there were encoding issues
        if (hadError) {
            parent_.error.emitSignal("Encoding error occurred - check logs");
        }
    }
    
    // A failure on the last iteration, after the top-of-loop check, still has to be
    // reported: otherwise only stop() learns of it, after the counter climbed.
    if (ffmpeg_.reportWriteFailure()) {
        parent_.error.emitSignal(
            "Recording failed while writing to disk -- the file is "
            "incomplete (the most common cause is a full volume)");
    }

    // Final stats update
    updateStats(startTime, lastFramesWritten, lastStatsUpdate, true);
    
    LOG_DEBUG("Encoding thread finishing");
}

void VideoRecorderThread::updateStats(TimePoint startTime,
                                      u64& lastFramesWritten,
                                      TimePoint& lastUpdate,
                                      bool isFinal) {
    auto now = std::chrono::steady_clock::now();
    
    std::lock_guard<std::mutex> lock(statsMutex_);
    
    // Read here, not only at stop(): a counter is worth watching move. updateStats
    // only runs on the encoding thread, the sole writer of what it reads, and
    // framesDropped is published right below so a reader sees both or neither.
    stats_.audioFramesDropped = ffmpeg_.audioResampleReport().droppedFrames;
    
    // Calculate elapsed time
    stats_.elapsed = std::chrono::duration_cast<Duration>(now - startTime);
    
    // Calculate FPS over the last interval
    auto intervalSecs = std::chrono::duration<f64>(now - lastUpdate).count();
    if (intervalSecs > 0) {
        u64 framesDelta = stats_.framesWritten - lastFramesWritten;
        stats_.avgFps = static_cast<f64>(framesDelta) / intervalSecs;
        
        // Also calculate overall encoding FPS
        auto totalSecs = std::chrono::duration<f64>(stats_.elapsed).count();
        if (totalSecs > 0) {
            stats_.encodingFps = static_cast<f64>(stats_.framesWritten) / totalSecs;
        }
    }
    
    lastFramesWritten = stats_.framesWritten;
    
    // Emit stats update signal (thread-safe via Qt queued connection in UI)
    if (!isFinal || stats_.framesWritten > 0) {
        parent_.statsUpdated.emitSignal(stats_);
    }
}

} // namespace vc
