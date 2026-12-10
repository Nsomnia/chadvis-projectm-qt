// LyricsSync.cpp - the lyrics/playback synchronisation engine.

#include "LyricsSync.hpp"
#include "audio/AudioEngine.hpp"
#include "core/Logger.hpp"
#include <QThread>
#include <QTimer>
#include <algorithm>

namespace vc {

LyricsSync::LyricsSync(AudioEngine* audio, QObject* parent)
    : QObject(parent), audio_(audio), updateTimer_(new QTimer(this)) {
    
    updateTimer_->setInterval(config_.updateIntervalMs);
    // The timer is the only thing that drives the position: syncNow() is the one place a
    // position is applied, so no caller can update state behind the timer's back and have
    // the next tick smooth the same instant twice.
    connect(updateTimer_, &QTimer::timeout, this, &LyricsSync::syncNow);
    
	if (audio_) {
		connect(audio_, &AudioEngine::stateChanged,
			this, [this](PlaybackState state) {
				onAudioStateChanged(state);
			}, Qt::QueuedConnection);

		// Queued, like stateChanged: this runs clear(), replacing lyrics_ and resetting
		// the position, which a direct call would do mid-emission of the transport.
		connect(audio_, &AudioEngine::trackChanged,
			this, [this]() {
				onAudioTrackChanged();
			}, Qt::QueuedConnection);
	}
}

LyricsSync::~LyricsSync() = default;

void LyricsSync::loadLyrics(const LyricsData& lyrics) {
    Q_ASSERT(QThread::currentThread() == thread());
    setState(LyricsSyncState::Loading);
    lyrics_ = lyrics;
    // Invariant: every assignment to lyrics_ resets currentPos_, so the cached
    // lineIndex can never outlive the lines it indexes.
    currentPos_ = LyricsSyncPosition();
    smoothedTime_ = 0.0f;
    // A seed belongs to the song that asked for it: a leftover from the previous track
    // would be drained against these lyrics.
    clearPendingPosition();

    if (lyrics_.empty()) {
        updateTimer_->stop();
        setState(LyricsSyncState::Error);
        LOG_WARN("LyricsSync: Loaded empty lyrics");
        return;
    }

    setState(LyricsSyncState::Ready);
    LOG_INFO("LyricsSync: Loaded {} lines", lyrics_.lineCount());

    if (audio_ && audio_->isPlaying()) {
        // Seeded, not applied: the drain lands on this value exactly and the
        // tick after it goes back to the transport.
        seedPendingPosition(audioPositionSeconds());
        start();
    }
}

void LyricsSync::clear() {
    Q_ASSERT(QThread::currentThread() == thread());
    updateTimer_->stop();
    lyrics_ = LyricsData();
    // Second and last site that replaces lyrics_; see loadLyrics for why the
    // reset is unconditional and adjacent.
    currentPos_ = LyricsSyncPosition();
    smoothedTime_ = 0.0f;
    // Third part of that invariant: a seed outliving clear() would be drained
    // against the next track loaded after it.
    clearPendingPosition();
    setState(LyricsSyncState::Idle);
}

void LyricsSync::start() {
    if (state_ == LyricsSyncState::Ready || state_ == LyricsSyncState::Paused) {
        setState(LyricsSyncState::Syncing);
        updateTimer_->start();
        LOG_DEBUG("LyricsSync: Started");
    }
}

void LyricsSync::stop() {
    updateTimer_->stop();
    if (hasLyrics()) {
        setState(LyricsSyncState::Ready);
    }
    LOG_DEBUG("LyricsSync: Stopped");
}

void LyricsSync::pause() {
    if (state_ == LyricsSyncState::Syncing) {
        updateTimer_->stop();
        setState(LyricsSyncState::Paused);
        LOG_DEBUG("LyricsSync: Paused");
    }
}

void LyricsSync::resume() {
    if (state_ == LyricsSyncState::Paused) {
        setState(LyricsSyncState::Syncing);
        updateTimer_->start();
        LOG_DEBUG("LyricsSync: Resumed");
    }
}

void LyricsSync::seek(f32 time) {
    Q_ASSERT(QThread::currentThread() == thread());
    if (lyrics_.empty()) {
        setState(LyricsSyncState::Error);
        return;
    }

    setState(LyricsSyncState::Seeking);
    // Seeded, not applied: applying here would smooth this instant twice, and the tick
    // could win with a transport position the seek has not reached, dragging the highlight
    // straight back.
    seedPendingPosition(time);
    
    // Return to appropriate state
    if (audio_ && audio_->isPlaying()) {
        setState(LyricsSyncState::Syncing);
    } else {
        setState(LyricsSyncState::Paused);
    }
    
    LOG_DEBUG("LyricsSync: Seek to {:.2f}s", time);
}

void LyricsSync::syncNow() {
    Q_ASSERT(QThread::currentThread() == thread());

    // One shot: consumed here so the tick after a seek goes back to the
    // transport instead of re-applying the same target.
    const bool seeded = hasPendingTime_;
    const f32 seed = pendingTime_;
    clearPendingPosition();

    if (lyrics_.empty()) return;

    if (seeded) {
        // A seed is a position, not a target: presetting the smoother makes the lerp a
        // no-op so one drain lands exactly on the seeded time -- the snap a seek should be.
        smoothedTime_ = seed;
    } else if (!audio_) {
        // Nothing seeded and no transport to sample.
        return;
    }

    updatePosition(seeded ? smoothedTime_ : audioPositionSeconds());
}

f32 LyricsSync::audioPositionSeconds() const {
    return audio_ ? static_cast<f32>(audio_->position().count()) / 1000.0f : 0.0f;
}

void LyricsSync::seedPendingPosition(f32 time) {
    pendingTime_ = std::max(0.0f, time);
    hasPendingTime_ = true;
}

void LyricsSync::clearPendingPosition() noexcept {
    pendingTime_ = 0.0f;
    hasPendingTime_ = false;
}

LyricsSyncPosition LyricsSync::getPosition() const {
    return currentPos_;
}

void LyricsSync::updatePosition(f32 time) {
    if (lyrics_.empty()) return;

    time = std::max(0.0f, time);
    smoothedTime_ = vc::lerp(smoothedTime_, time, config_.smoothingFactor);

    LyricsSyncPosition newPos;
    newPos.time = smoothedTime_;

    int lineIdx = lyrics_.findLineIndex(smoothedTime_);
    newPos.lineIndex = lineIdx;

    if (lineIdx >= 0 && lineIdx < static_cast<int>(lyrics_.lines.size())) {
        const auto& line = lyrics_.lines[lineIdx];
        newPos.isInstrumental = line.isInstrumental;

        if (line.isSynced && line.endTime > line.startTime) {
            newPos.lineProgress = std::clamp(
                (smoothedTime_ - line.startTime) / (line.endTime - line.startTime),
                0.0f, 1.0f);
        }

        if (config_.emitWordChanges && !line.words.empty()) {
            int wordIdx = line.getActiveWordIndex(smoothedTime_);
            newPos.wordIndex = wordIdx;

            if (wordIdx >= 0 && wordIdx < static_cast<int>(line.words.size())) {
                const auto& word = line.words[wordIdx];
                newPos.wordProgress = std::clamp(word.getProgress(smoothedTime_),
                                                0.0f, 1.0f);
            }
        }
    }

    detectChanges(currentPos_, newPos);

    currentPos_ = newPos;
    positionChanged.emitSignal(currentPos_);
}

void LyricsSync::detectChanges(const LyricsSyncPosition& oldPos, 
                               const LyricsSyncPosition& newPos) {
    // Line change
    if (newPos.lineIndex != oldPos.lineIndex) {
        lineChanged.emitSignal(newPos.lineIndex);
        
        // Check for section changes (instrumental)
        if (newPos.isInstrumental && config_.instrumentalDetection) {
            eventOccurred.emitSignal(LyricsSyncEvent::Instrumental);
        }
        
        // Check for end of lyrics
        if (newPos.lineIndex < 0 && oldPos.lineIndex >= 0) {
            if (oldPos.lineIndex == static_cast<int>(lyrics_.lines.size()) - 1) {
                eventOccurred.emitSignal(LyricsSyncEvent::EndOfLyrics);
            }
        }
    }
    
    // Word change
    if (config_.emitWordChanges) {
        if (newPos.wordIndex != oldPos.wordIndex || 
            newPos.lineIndex != oldPos.lineIndex) {
            wordChanged.emitSignal(newPos.lineIndex, newPos.wordIndex);
        }
    }
}

void LyricsSync::setState(LyricsSyncState newState) {
    if (state_ != newState) {
        state_ = newState;
        stateChanged.emitSignal(state_);
    }
}

void LyricsSync::setConfig(const Config& config) {
    config_ = config;
    updateTimer_->setInterval(config_.updateIntervalMs);
}

LyricsSync::Config LyricsSync::getConfig() const {
    return config_;
}

void LyricsSync::jumpToLine(size_t lineIndex) {
    if (lineIndex < lyrics_.lines.size()) {
        f32 targetTime = lyrics_.lines[lineIndex].startTime;
        seek(targetTime);
        
        if (audio_) {
            audio_->seek(Duration(static_cast<i64>(targetTime * 1000)));
        }
    }
}

std::vector<const LyricsLine*> LyricsSync::getUpcomingLines(size_t count) const {
    std::vector<const LyricsLine*> result;

    // Anchor rule, deliberately NOT LyricsBridge's: an unset index (-1, "no active line")
    // is read here as "line 0 is current", so the walk starts *after* line 0, where the
    // bridge reads the same -1 as "the whole song is still to come" and includes it. That is
    // the one documented divergence, it is why the bridge does not delegate here, and
    // bridgeAndSyncUpcomingLinesAgreeExceptAtTheAnchor pins it. Do not harmonise the two.
    const int anchor = currentPos_.lineIndex < 0 ? 0 : currentPos_.lineIndex;

    // currentPos_ is a cache, not a view of the live vector, so the anchor is resolved
    // through checkedIndex: an anchor that outlived its lines is out of range and there is
    // nothing after it. The walk is bounded by the real distance to the last line rather
    // than by the caller's count -- `for (i = 0; i < count; ++i)` with count == SIZE_MAX
    // runs the full width of size_t and the sum wraps. min() is exact, so legitimate results
    // are unchanged: the old loop pushed precisely this many lines.
    size_t window = 0;
    if (const auto first = checkedIndex(lyrics_.lines, anchor)) {
        window = std::min(count, lyrics_.lines.size() - *first - 1);
    }

    for (size_t i = 0; i < window; ++i) {
        // checkedIndex stays the thing that proves the index; `window` only
        // decides when to stop walking, exactly as in getContextLines.
        if (const auto idx = checkedIndex(lyrics_.lines, anchor + static_cast<int>(i) + 1)) {
            result.push_back(&lyrics_.lines[*idx]);
        }
    }

    return result;
}

std::vector<const LyricsLine*> LyricsSync::getContextLines(size_t before, 
                                                           size_t after) const {
    std::vector<const LyricsLine*> result;
    
    // currentPos_ is a cache: once lyrics_ is replaced the cached lineIndex can name a line
    // the new song does not have. Every index here goes through checkedIndex, which applies
    // both bounds in one place; the loops below only decide how far to walk.
    const auto current = checkedIndex(lyrics_.lines, currentPos_.lineIndex);
    if (!current) return result;
    const int currentIdx = static_cast<int>(*current);
    
    // Bounded by the first line rather than by `before`: a caller-supplied `before` near
    // SIZE_MAX otherwise spins for two billion iterations to find nothing below index 0.
    const int beforeCount = static_cast<int>(std::min(before, static_cast<size_t>(currentIdx)));
    for (int i = beforeCount; i > 0; --i) {
        if (auto idx = checkedIndex(lyrics_.lines, currentIdx - i)) {
            result.push_back(&lyrics_.lines[*idx]);
        }
    }
    
    // Add current line
    result.push_back(&lyrics_.lines[*current]);
    
    // Bounded by the last line rather than by `after`, for the same reason: nothing past
    // the end of the song to report. checkedIndex still proves each index.
    const int lastIdx = static_cast<int>(lyrics_.lines.size() - 1);
    for (int i = 1; i <= after && currentIdx + i <= lastIdx; ++i) {
        if (auto idx = checkedIndex(lyrics_.lines, currentIdx + i)) {
            result.push_back(&lyrics_.lines[*idx]);
        }
    }
    
    return result;
}

void LyricsSync::onAudioStateChanged(PlaybackState state) {
    switch (state) {
    case PlaybackState::Playing:
        if (state_ == LyricsSyncState::Ready || state_ == LyricsSyncState::Paused) {
            start();
        }
        break;
    case PlaybackState::Paused:
        pause();
        break;
    case PlaybackState::Stopped:
        stop();
        break;
    }
}

void LyricsSync::onAudioTrackChanged() {
    // Clear current lyrics - new track will load new lyrics
    clear();
}

// LyricsSyncInterpolator implementations

LyricsSyncPosition LyricsSyncInterpolator::lerp(const LyricsSyncPosition& a,
                                               const LyricsSyncPosition& b,
                                               f32 t) {
    t = std::clamp(t, 0.0f, 1.0f);
    LyricsSyncPosition result;
    result.time = a.time + (b.time - a.time) * t;
    result.lineProgress = a.lineProgress + (b.lineProgress - a.lineProgress) * t;
    result.wordProgress = a.wordProgress + (b.wordProgress - a.wordProgress) * t;
    
    // Use B's indices if we're past halfway
    if (t > 0.5f) {
        result.lineIndex = b.lineIndex;
        result.wordIndex = b.wordIndex;
        result.isInstrumental = b.isInstrumental;
    } else {
        result.lineIndex = a.lineIndex;
        result.wordIndex = a.wordIndex;
        result.isInstrumental = a.isInstrumental;
    }
    
    return result;
}

LyricsSyncPosition LyricsSyncInterpolator::smoothStep(const LyricsSyncPosition& a,
                                                     const LyricsSyncPosition& b,
                                                     f32 t) {
    // Smooth step: 3t^2 - 2t^3
    f32 smoothT = t * t * (3.0f - 2.0f * t);
    return lerp(a, b, smoothT);
}

LyricsSyncPosition LyricsSyncInterpolator::predict(const LyricsSyncPosition& current,
                                                  f32 deltaTime,
                                                  const LyricsData& lyrics) {
    LyricsSyncPosition predicted = current;
    predicted.time += deltaTime;
    
    // Find predicted line
    int lineIdx = lyrics.findLineIndex(predicted.time);
    predicted.lineIndex = lineIdx;
    
    if (lineIdx >= 0 && lineIdx < static_cast<int>(lyrics.lines.size())) {
        const auto& line = lyrics.lines[lineIdx];
        predicted.isInstrumental = line.isInstrumental;
        
        if (line.isSynced && line.endTime > line.startTime) {
            predicted.lineProgress = std::clamp(
                (predicted.time - line.startTime) /
                    (line.endTime - line.startTime),
                0.0f, 1.0f);
        }
        
        // Predict word
        int wordIdx = line.getActiveWordIndex(predicted.time);
        predicted.wordIndex = wordIdx;
        
        if (wordIdx >= 0 && wordIdx < static_cast<int>(line.words.size())) {
            const auto& word = line.words[wordIdx];
            predicted.wordProgress = std::clamp(word.getProgress(predicted.time),
                                                0.0f, 1.0f);
        }
    }
    
    return predicted;
}

} // namespace vc
