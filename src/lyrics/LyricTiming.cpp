// LyricTiming.cpp - the reflow map, history, plausibility rules and TOML round trip
// for LyricTimingDocument. Read the header first: it carries the reasoning, this file
// the arithmetic. A leaf: no Qt widget, no audio device, no network, so the unit test
// exercises the whole model under a QCoreApplication.

#include "lyrics/LyricTiming.hpp"

// Q_OS_WIN must be known before the platform block at the bottom; same reason as
// ConfigLoader.cpp and RenderJob.cpp.
#include <QtGlobal>

#include "core/Logger.hpp"

#include <toml++/toml.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <ranges>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace vc::lyricstiming {

namespace {

/// The monotone piecewise-linear map on one span: `ox0 -> ax0`, `ox1 -> ax1`.
///
/// A degenerate span (ox1 == ox0) cannot be divided by and falls back to a rigid
/// translation by the left node's own correction: reachable only from an adopted,
/// unordered document, since pinAnchor refuses such a pin, and an infinity would be
/// a worse outcome than one word being a little wrong.
[[nodiscard]] f64 mapSpan(f64 x, f64 ox0, f64 ox1, f64 ax0, f64 ax1) noexcept {
    const f64 span = ox1 - ox0;
    if (!(span > 0.0)) {
        return x + (ax0 - ox0);
    }
    return ax0 + (x - ox0) * ((ax1 - ax0) / span);
}

[[nodiscard]] TimingFault fault(TimingError code, std::string detail) {
    return TimingFault{code, std::move(detail)};
}

/// toml++ 3.4.0 imbues std::locale::classic() before printing a double, so a
/// comma-decimal locale cannot corrupt the file (impl/print_to_stream.inl).
[[nodiscard]] std::string readString(const toml::table& tbl, std::string_view key,
                                     std::string_view fallback = {}) {
    if (const auto node = tbl[key]) {
        if (auto value = node.value<std::string>()) {
            return *value;
        }
    }
    return std::string(fallback);
}

/// Absent or wrong type falls back, because a hand-edited file can be anything; the
/// *required* keys are checked by decodeDocument first, so this covers optional ones.
template <typename T>
[[nodiscard]] T readScalar(const toml::table& tbl, std::string_view key, T fallback) {
    if (const auto node = tbl[key]) {
        if (auto value = node.value<T>()) {
            return *value;
        }
    }
    return fallback;
}

[[nodiscard]] std::optional<u32> readVersion(const toml::table& tbl, std::string_view key) {
    if (const auto node = tbl[key]) {
        if (auto value = node.value<std::int64_t>()) {
            if (*value < 0) {
                return std::nullopt;
            }
            return static_cast<u32>(*value);
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<Pin> pinFromSlug(std::string_view slug) {
    // Closed vocabulary: an unknown token is refused rather than treated as None,
    // because defaulting would let a typo *release* a pin the user set.
    if (slug == "none") return Pin::None;
    if (slug == "onset") return Pin::Onset;
    if (slug == "full") return Pin::Full;
    return std::nullopt;
}

[[nodiscard]] std::string_view pinSlug(Pin pin) noexcept {
    switch (pin) {
        case Pin::None:
            return "none";
        case Pin::Onset:
            return "onset";
        case Pin::Full:
            return "full";
    }
    return "none";
}

/// Flush to stable storage so a crash right after the rename cannot leave a
/// half-written document. std::ofstream exposes no handle, so the path is reopened;
/// neither flag truncates or writes (fsync requires write access).
void flushToDisk(const fs::path& path) {
#ifdef Q_OS_WIN
    // FlushFileBuffers fails with ERROR_ACCESS_DENIED on a read-only handle.
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        LOG_WARN("Lyric timing save: could not reopen {} to flush it: error {}", path.string(),
                 static_cast<int>(::GetLastError()));
        return;
    }
    const BOOL flushed = ::FlushFileBuffers(h);
    // Captured before CloseHandle, which may itself clobber the last error.
    const DWORD flushError = ::GetLastError();
    ::CloseHandle(h);
    if (!flushed)
        LOG_WARN("Lyric timing save: could not flush {}: error {}", path.string(),
                 static_cast<int>(flushError));
#else
    // fsync(2) fails with EBADF without write access, so O_WRONLY -- and NOT O_TRUNC,
    // which would empty the file about to be renamed into place.
    const int fd = ::open(path.c_str(), O_WRONLY);
    if (fd < 0) {
        LOG_WARN("Lyric timing save: could not reopen {} to flush it: errno {}", path.string(),
                 errno);
        return;
    }
    const int rc = ::fsync(fd);
    const int syncErrno = errno;
    ::close(fd);
    if (rc != 0)
        LOG_WARN("Lyric timing save: could not flush {}: errno {}", path.string(), syncErrno);
#endif
}

/// Rename `temp` over `dest`, replacing an existing destination where the platform
/// insists on being told.
[[nodiscard]] bool replaceFile(const fs::path& temp, const fs::path& dest, std::error_code& ec) {
#ifdef Q_OS_WIN
    if (::MoveFileExW(temp.c_str(), dest.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ec.clear();
        return true;
    }
    ec = std::error_code(static_cast<int>(::GetLastError()), std::system_category());
    return false;
#else
    // The error_code overload returns void: success is a cleared ec, not a bool (the
    // same mistake is in ConfigLoader.cpp's history).
    fs::rename(temp, dest, ec);
    return !ec;
#endif
}

} // namespace

// ── Names ──

std::string_view timingErrorName(const TimingError error) noexcept {
    switch (error) {
        case TimingError::IndexOutOfRange:
            return "word index out of range";
        case TimingError::NonFiniteTime:
            return "time is not finite";
        case TimingError::NegativeTime:
            return "time is negative";
        case TimingError::WouldCrossAnchor:
            return "pin would cross a neighbouring anchor";
        case TimingError::NotAnchored:
            return "word is not anchored";
        case TimingError::ZeroNudge:
            return "nudge of exactly zero";
        case TimingError::NothingToUndo:
            return "nothing to undo";
        case TimingError::NothingToRedo:
            return "nothing to redo";
        case TimingError::UnsupportedSchema:
            return "unsupported schema version";
        case TimingError::MalformedBody:
            return "malformed document";
        case TimingError::WriteFailed:
            return "write failed";
        case TimingError::MissingFile:
            return "file not found";
    }
    return "unknown error";
}

std::string_view editKindName(const EditKind kind) noexcept {
    switch (kind) {
        case EditKind::Pin:
            return "pin";
        case EditKind::Unpin:
            return "unpin";
        case EditKind::Nudge:
            return "nudge";
        case EditKind::Interaction:
            return "interaction";
    }
    return "unknown";
}

std::string_view violationKindName(const ViolationKind kind) noexcept {
    switch (kind) {
        case ViolationKind::NonFiniteTime:
            return "non-finite time";
        case ViolationKind::NegativeTime:
            return "negative time";
        case ViolationKind::NegativeDuration:
            return "negative duration";
        case ViolationKind::SubQuantumDuration:
            return "shorter than the ASS centisecond quantum";
        case ViolationKind::SubFrameDuration:
            return "shorter than one rendered frame";
        case ViolationKind::OutOfOrderStart:
            return "starts before the previous word";
        case ViolationKind::Overlap:
            return "overlaps the next word";
        case ViolationKind::DurationOutlier:
            return "duration is an outlier against the document median";
        case ViolationKind::BeyondDocumentEnd:
            return "ends after the media duration";
    }
    return "unknown violation";
}

std::string_view driftStatusName(const DriftStatus status) noexcept {
    switch (status) {
        case DriftStatus::Ok:
            return "ok";
        case DriftStatus::NoWords:
            return "document has no words";
        case DriftStatus::TooFewObservations:
            return "too few usable observations to measure drift";
        case DriftStatus::IndexOutOfRange:
            return "an observation named a word the document does not have";
    }
    return "unknown status";
}

// ── Document ──

LyricTimingDocument LyricTimingDocument::adopt(std::vector<TimedWord> words) {
    LyricTimingDocument document;
    // Base stamped here and never again: every later edit maps from it.
    for (auto& word : words) {
        word.baseStartSeconds = word.startSeconds;
        word.baseEndSeconds = word.endSeconds;
    }
    document.words_ = std::move(words);
    return document;
}

usize LyricTimingDocument::anchorCount() const noexcept {
    usize count = 0;
    for (const auto& word : words_) {
        if (word.pin != Pin::None) {
            ++count;
        }
    }
    return count;
}

std::optional<usize> LyricTimingDocument::prevAnchorIndex(const usize index) const noexcept {
    for (usize i = index; i > 0; --i) {
        if (words_[i - 1].pin != Pin::None) {
            return i - 1;
        }
    }
    return std::nullopt;
}

std::optional<usize> LyricTimingDocument::nextAnchorIndex(const usize index) const noexcept {
    for (usize i = index + 1; i < words_.size(); ++i) {
        if (words_[i].pin != Pin::None) {
            return i;
        }
    }
    return std::nullopt;
}

ReflowOutcome LyricTimingDocument::applyReflow(const std::vector<TimedWord>& old,
                                               std::vector<TimedWord>& candidate) const {
    ReflowOutcome outcome;

    // Anchored words are settled FIRST, unconditionally: the span map returns early
    // with no second anchor and one anchor is the common case. Settling them afterwards
    // would leave a pinned word's onset moved with its offset behind -- a duration
    // change nobody asked for that can invert a short word. `Onset` translates rigidly
    // (the user said when it begins, not how long it lasts); `Full` keeps both ends.
    for (usize i = 0; i < candidate.size(); ++i) {
        if (candidate[i].pin == Pin::Onset) {
            // Duration from the BASE onset: old[i].startSeconds is already reflowed,
            // so re-pinning would compound the previous correction into the duration.
            candidate[i].endSeconds = candidate[i].startSeconds +
                                      (candidate[i].baseEndSeconds -
                                       candidate[i].baseStartSeconds);
        }
    }

    std::vector<usize> nodes;
    nodes.reserve(candidate.size());
    for (usize i = 0; i < candidate.size(); ++i) {
        if (candidate[i].pin != Pin::None) {
            nodes.push_back(i);
        }
    }
    if (nodes.size() < 2) {
        // Zero or one node: no span to interpolate, and nothing outside the outermost
        // anchors moves, so everything else stays where it was.
        return outcome;
    }

    // `nodes.front()` and `nodes.back()` bound the mapped region. Outside it the map
    // is the identity, which is the whole of the "local" half of the model.
    const usize first = nodes.front();
    const usize last = nodes.back();

    // BASE positions on the "before" side, current ones on the "after" side. Mixing
    // them makes the slope a function of how many pins came before.
    const auto mapValue = [&](const f64 x) -> f64 {
        if (x <= old[first].baseStartSeconds) {
            return x;
        }
        if (x >= old[last].baseStartSeconds) {
            return x;
        }
        for (usize j = 1; j < nodes.size(); ++j) {
            if (x <= old[nodes[j]].baseStartSeconds) {
                return mapSpan(x, old[nodes[j - 1]].baseStartSeconds,
                               old[nodes[j]].baseStartSeconds,
                               candidate[nodes[j - 1]].startSeconds,
                               candidate[nodes[j]].startSeconds);
            }
        }
        return x;
    };

    for (usize i = 0; i < candidate.size(); ++i) {
        if (candidate[i].pin != Pin::None) {
            // Settled above: a node's onset is already its own mapped value.
            continue;
        }
        // Base position and base duration, not current ones: an untouched word lands
        // where the model says regardless of how many reflows have run.
        const f64 baseDuration = old[i].baseEndSeconds - old[i].baseStartSeconds;
        const f64 start = mapValue(old[i].baseStartSeconds);
        const f64 end = start + baseDuration;
        if (start != candidate[i].startSeconds || end != candidate[i].endSeconds) {
            ++outcome.movedWords;
            candidate[i].startSeconds = start;
            candidate[i].endSeconds = end;
        }
    }
    return outcome;
}

std::expected<ReflowOutcome, TimingFault> LyricTimingDocument::pinAnchor(const usize index,
                                                                         const f64 seconds) {
    if (index >= words_.size()) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange,
                      "word " + std::to_string(index) + " of " + std::to_string(words_.size())));
    }
    if (!std::isfinite(seconds)) {
        return std::unexpected(fault(TimingError::NonFiniteTime, "a pin time must be finite; " +
                                                                         std::to_string(seconds) +
                                                                         " names no instant"));
    }
    if (seconds < 0.0) {
        return std::unexpected(
                fault(TimingError::NegativeTime, "pin time " + std::to_string(seconds)));
    }

    // Anchors stay ordered along the index axis, which keeps the reflow map monotone.
    // Checked against *current* onsets, so a re-pin is checked against its neighbours.
    if (const auto lo = prevAnchorIndex(index)) {
        if (seconds <= words_[*lo].startSeconds) {
            return std::unexpected(fault(TimingError::WouldCrossAnchor,
                                         "pin " + std::to_string(seconds) +
                                                 " is at or before the anchor on word " +
                                                 std::to_string(*lo) + " at " +
                                                 std::to_string(words_[*lo].startSeconds)));
        }
    }
    if (const auto hi = nextAnchorIndex(index)) {
        if (seconds >= words_[*hi].startSeconds) {
            return std::unexpected(fault(TimingError::WouldCrossAnchor,
                                         "pin " + std::to_string(seconds) +
                                                 " is at or after the anchor on word " +
                                                 std::to_string(*hi) + " at " +
                                                 std::to_string(words_[*hi].startSeconds)));
        }
    }

    auto before = words_;
    const f64 previous = words_[index].startSeconds;

    std::vector<TimedWord> candidate = words_;
    candidate[index].startSeconds = seconds;
    // A re-pin must never demote a `Full` word: the offset is still the user's, and
    // the only way to release it is `removeAnchor`.
    if (candidate[index].pin == Pin::None) {
        candidate[index].pin = Pin::Onset;
    }

    ReflowOutcome outcome = applyReflow(before, candidate);
    outcome.deltaSeconds = seconds - previous;

    words_ = std::move(candidate);
    pushEdit(EditKind::Pin, index, std::move(before));
    return outcome;
}

std::expected<ReflowOutcome, TimingFault> LyricTimingDocument::removeAnchor(const usize index) {
    if (index >= words_.size()) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange,
                      "word " + std::to_string(index) + " of " + std::to_string(words_.size())));
    }
    if (words_[index].pin == Pin::None) {
        return std::unexpected(fault(TimingError::NotAnchored, "word " + std::to_string(index)));
    }

    auto before = words_;
    const f64 previous = words_[index].startSeconds;

    std::vector<TimedWord> candidate = words_;
    candidate[index].pin = Pin::None;

    // Releasing a node collapses the two spans around it; applyReflow rebuilds the map
    // with no node at `index`, which is what frees it.
    ReflowOutcome outcome = applyReflow(before, candidate);
    outcome.deltaSeconds = candidate[index].startSeconds - previous;

    words_ = std::move(candidate);
    pushEdit(EditKind::Unpin, index, std::move(before));
    return outcome;
}

f64 LyricTimingDocument::clampPin(const usize index, const f64 proposedSeconds) const noexcept {
    if (index >= words_.size() || !std::isfinite(proposedSeconds)) {
        return 0.0;
    }
    f64 value = std::max(0.0, proposedSeconds);
    const auto lo = prevAnchorIndex(index);
    if (!lo) {
        return value;
    }

    // nextafter, not arithmetic: lo.start + epsilon is not reliably the next double,
    // and a value equal to the bound is one pinAnchor refuses.
    constexpr f64 kInfinity = std::numeric_limits<f64>::infinity();
    const f64 lower = std::nextafter(words_[*lo].startSeconds, kInfinity);
    value = std::max(value, lower);

    if (const auto hi = nextAnchorIndex(index)) {
        const f64 upper = std::nextafter(words_[*hi].startSeconds, -kInfinity);
        // An empty interval only comes from an adopted, unordered document; the lower
        // bound wins rather than returning a value pinAnchor would refuse.
        if (lower <= upper) {
            value = std::min(value, upper);
        }
    }
    return value;
}

namespace {

/// The shared body of every nudge* entry point.
///
/// Clamping applies in one fixed order and the second bound wins: an already-overlapping
/// document has no admissible delta, and checkPlausibility is how that is found out.
[[nodiscard]] std::expected<NudgeOutcome, TimingFault> applyNudge(std::vector<TimedWord>& words,
                                                                  const usize first,
                                                                  const usize last,
                                                                  const f64 deltaSeconds) {
    if (first >= words.size() || last >= words.size() || first > last) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange, "range [" + std::to_string(first) + ", " +
                                                            std::to_string(last) + "] of " +
                                                            std::to_string(words.size())));
    }
    if (!std::isfinite(deltaSeconds)) {
        return std::unexpected(fault(TimingError::NonFiniteTime, "a nudge delta must be finite"));
    }

    NudgeOutcome outcome;
    outcome.requestedSeconds = deltaSeconds;
    if (deltaSeconds == 0.0) {
        // Refused, not applied: a QML animated value reports its starting value as a
        // change, and one undo entry per starting value would flood the history.
        return std::unexpected(
                fault(TimingError::ZeroNudge, "a nudge of exactly zero is not an edit"));
    }

    f64 applied = deltaSeconds;
    if (first > 0) {
        applied = std::max(applied, words[first - 1].endSeconds - words[first].startSeconds);
    }
    if (last + 1 < words.size()) {
        applied = std::min(applied, words[last + 1].startSeconds - words[last].endSeconds);
    }

    outcome.appliedSeconds = applied;
    outcome.clamped = applied != deltaSeconds;
    outcome.movedWords = last - first + 1;
    for (usize i = first; i <= last; ++i) {
        words[i].startSeconds += applied;
        words[i].endSeconds += applied;
        // The nudge is promoted to a pin, which is what lets it survive a later
        // reflow. See the header, @section Anchors are the only constraint class.
        words[i].pin = Pin::Full;
    }
    return outcome;
}

} // namespace

std::expected<NudgeOutcome, TimingFault> LyricTimingDocument::nudgeWord(const usize index,
                                                                        const f64 deltaSeconds) {
    if (index >= words_.size()) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange,
                      "word " + std::to_string(index) + " of " + std::to_string(words_.size())));
    }
    auto before = words_;
    auto outcome = applyNudge(words_, index, index, deltaSeconds);
    if (!outcome) {
        return outcome;
    }
    pushEdit(EditKind::Nudge, index, std::move(before));
    return outcome;
}

std::expected<NudgeOutcome, TimingFault>
LyricTimingDocument::nudgeRange(const usize first, const usize last, const f64 deltaSeconds) {
    if (first >= words_.size() || last >= words_.size() || first > last) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange, "range [" + std::to_string(first) + ", " +
                                                            std::to_string(last) + "] of " +
                                                            std::to_string(words_.size())));
    }
    auto before = words_;
    auto outcome = applyNudge(words_, first, last, deltaSeconds);
    if (!outcome) {
        return outcome;
    }
    pushEdit(EditKind::Nudge, first, std::move(before));
    return outcome;
}

std::expected<NudgeOutcome, TimingFault> LyricTimingDocument::nudgeRipple(const usize index,
                                                                          const f64 deltaSeconds) {
    if (index >= words_.size()) {
        return std::unexpected(
                fault(TimingError::IndexOutOfRange,
                      "word " + std::to_string(index) + " of " + std::to_string(words_.size())));
    }
    auto before = words_;
    auto outcome = applyNudge(words_, index, words_.size() - 1, deltaSeconds);
    if (!outcome) {
        return outcome;
    }
    pushEdit(EditKind::Nudge, index, std::move(before));
    return outcome;
}

// ── History ──

void LyricTimingDocument::beginInteraction(const std::string_view label) {
    ++interactionDepth_;
    if (interactionDepth_ == 1) {
        interactionLabel_.assign(label);
    }
    // An open bracket is already the coalescing rule; a leftover implicit chain must
    // not merge into it.
    chain_.reset();
}

void LyricTimingDocument::endInteraction() noexcept {
    if (interactionDepth_ > 0) {
        --interactionDepth_;
    }
    if (interactionDepth_ == 0) {
        interactionLabel_.clear();
    }
    chain_.reset();
}

void LyricTimingDocument::commit() noexcept { chain_.reset(); }

void LyricTimingDocument::pushEdit(const EditKind kind, const usize target,
                                   std::vector<TimedWord> before) {
    const EditStamp stamp{kind, target};

    // Both merge rules keep the pre-image of the *first* edit in the chain. Overwriting
    // it is the classic drag-undo bug: undo restores one step into the gesture instead
    // of unwinding it.
    bool merge = false;
    if (!undo_.empty()) {
        if (interactionDepth_ > 0) {
            // Inside a bracket the trailing entry is the bracket itself when the prior
            // edit was also inside it; target is not compared -- a drag is one gesture.
            merge = undo_.back().stamp.kind == EditKind::Interaction;
        } else {
            merge = chain_.has_value() && *chain_ == stamp;
        }
    }

    if (!merge) {
        const EditStamp recorded =
                interactionDepth_ > 0 ? EditStamp{EditKind::Interaction, target} : stamp;
        undo_.push_back(Entry{recorded, std::move(before)});
        if (undo_.size() > kMaxUndoDepth) {
            // Drop the oldest. O(n) on a 129-element vector of vectors, at a human
            // edit rate.
            undo_.erase(undo_.begin());
        }
    }

    // Any new edit invalidates the redo branch. Doing this unconditionally is why a
    // merged edit does not need to clear `redo_` separately.
    redo_.clear();
    chain_.reset();
    if (interactionDepth_ == 0) {
        chain_ = stamp;
    }
}

std::expected<void, TimingFault> LyricTimingDocument::undo() {
    if (undo_.empty()) {
        return std::unexpected(fault(TimingError::NothingToUndo, "history is empty"));
    }
    Entry entry = std::move(undo_.back());
    undo_.pop_back();
    // The state being left *is* the state a redo must restore, so the redo entry
    // carries the same shape as an undo entry.
    redo_.push_back(Entry{entry.stamp, words_});
    words_ = std::move(entry.before);
    // A merge into the entry we just restored would record the next edit's pre-image
    // two steps back, so the chain is broken here rather than at the next push.
    chain_.reset();
    return {};
}

std::expected<void, TimingFault> LyricTimingDocument::redo() {
    if (redo_.empty()) {
        return std::unexpected(fault(TimingError::NothingToRedo, "history is empty"));
    }
    Entry entry = std::move(redo_.back());
    redo_.pop_back();
    undo_.push_back(Entry{entry.stamp, words_});
    words_ = std::move(entry.before);
    chain_.reset();
    return {};
}

void LyricTimingDocument::clearHistory() noexcept {
    undo_.clear();
    redo_.clear();
    chain_.reset();
    interactionDepth_ = 0;
    interactionLabel_.clear();
}

// ── Plausibility ──

usize PlausibilityReport::violationCount() const noexcept {
    usize count = 0;
    for (const auto& finding : findings) {
        if (finding.severity == Severity::Violation) {
            ++count;
        }
    }
    return count;
}

usize PlausibilityReport::warningCount() const noexcept {
    return findings.size() - violationCount();
}

bool PlausibilityReport::has(const ViolationKind kind) const noexcept {
    for (const auto& finding : findings) {
        if (finding.kind == kind) {
            return true;
        }
    }
    return false;
}

PlausibilityReport checkPlausibility(const std::span<const TimedWord> words,
                                     const std::optional<f64> mediaDurationSeconds) {
    PlausibilityReport report;
    if (words.empty()) {
        return report;
    }
    report.findings.reserve(words.size());

    const auto add = [&report](const ViolationKind kind, const Severity severity, const usize index,
                               const usize other, const f64 measured, const f64 limit) {
        report.findings.push_back(
                PlausibilityFinding{kind, severity, index, other, measured, limit});
    };

    // ── per-word ─────────────────────────────────────────────────────────
    std::vector<f64> durations;
    durations.reserve(words.size());
    for (usize i = 0; i < words.size(); ++i) {
        const TimedWord& word = words[i];
        if (!std::isfinite(word.startSeconds) || !std::isfinite(word.endSeconds)) {
            // Reported alone, word skipped: every rule below compares against a finite
            // bound and a NaN compares false against all of them, so continuing would
            // report a silence -- indistinguishable from "checked and fine".
            add(ViolationKind::NonFiniteTime, Severity::Violation, i, kNoSecondWord,
                word.startSeconds, 0.0);
            continue;
        }
        if (word.startSeconds < 0.0 || word.endSeconds < 0.0) {
            add(ViolationKind::NegativeTime, Severity::Violation, i, kNoSecondWord,
                std::min(word.startSeconds, word.endSeconds), 0.0);
        }

        const f64 duration = word.endSeconds - word.startSeconds;
        if (duration < 0.0) {
            add(ViolationKind::NegativeDuration, Severity::Violation, i, kNoSecondWord, duration,
                0.0);
            continue;
        }
        durations.push_back(duration);

        // `else if`, not two findings: a word below the quantum is also below one frame,
        // and two findings would describe one problem. The quantum is first as the tighter
        // bound and the more fundamental one -- the output cannot carry it at all.
        if (duration < kAssCentisecondSeconds) {
            add(ViolationKind::SubQuantumDuration, Severity::Warning, i, kNoSecondWord, duration,
                kAssCentisecondSeconds);
        } else if (duration < kSubFrameSeconds) {
            add(ViolationKind::SubFrameDuration, Severity::Warning, i, kNoSecondWord, duration,
                kSubFrameSeconds);
        }

        if (mediaDurationSeconds && word.endSeconds > *mediaDurationSeconds) {
            add(ViolationKind::BeyondDocumentEnd, Severity::Warning, i, kNoSecondWord,
                word.endSeconds, *mediaDurationSeconds);
        }
    }

    // ── pairwise ─────────────────────────────────────────────────────────
    for (usize i = 0; i + 1 < words.size(); ++i) {
        const TimedWord& here = words[i];
        const TimedWord& next = words[i + 1];
        if (!std::isfinite(here.startSeconds) || !std::isfinite(here.endSeconds) ||
            !std::isfinite(next.startSeconds)) {
            // Already reported per word; skipping avoids a duplicate finding.
            continue;
        }
        if (next.startSeconds < here.startSeconds) {
            add(ViolationKind::OutOfOrderStart, Severity::Violation, i, i + 1,
                next.startSeconds - here.startSeconds, 0.0);
        } else if (next.startSeconds < here.endSeconds - kOverlapToleranceSeconds) {
            // Warning, not violation: two voices genuinely overlap in this genre, so
            // calling it an error would be wrong about real material.
            add(ViolationKind::Overlap, Severity::Warning, i, i + 1,
                here.endSeconds - next.startSeconds, kOverlapToleranceSeconds);
        }
    }

    // ── duration outlier ─────────────────────────────────────────────────
    if (words.size() >= kMinWordsForDurationMedian && durations.size() >= 2) {
        // nth_element puts the element that *would* sit at size/2 in sorted order there,
        // in linear time. Upper median for an even count: the lower one would flag a word
        // the upper excuses, the wrong direction for a checker.
        const usize middle = durations.size() / 2;
        std::nth_element(durations.begin(), durations.begin() + static_cast<std::ptrdiff_t>(middle),
                         durations.end());
        const f64 median = durations[middle];
        if (median > 0.0) {
            const f64 limit = median * kDurationOutlierFactor;
            for (usize i = 0; i < words.size(); ++i) {
                const TimedWord& word = words[i];
                if (!std::isfinite(word.startSeconds) || !std::isfinite(word.endSeconds)) {
                    continue;
                }
                const f64 duration = word.endSeconds - word.startSeconds;
                if (duration > limit) {
                    add(ViolationKind::DurationOutlier, Severity::Warning, i, kNoSecondWord,
                        duration, limit);
                }
            }
        }
    }

    return report;
}

// ── Drift ──

DriftReport measureDrift(const std::span<const TimedWord> document,
                         const std::span<const AlignedWord> observed) {
    DriftReport report;
    if (document.empty()) {
        report.status = DriftStatus::NoWords;
        return report;
    }

    std::vector<f64> offsets;
    offsets.reserve(observed.size());
    for (const AlignedWord& observation : observed) {
        // Out-of-range index is a refusal, not a discard: the producer and the document
        // disagree about the words, and a subset would describe the wrong document.
        if (observation.wordIndex >= document.size()) {
            report.status = DriftStatus::IndexOutOfRange;
            return report;
        }
        if (!std::isfinite(observation.seconds) || !std::isfinite(observation.confidence) ||
            observation.confidence < kMinimumAlignmentConfidence) {
            ++report.rejectedObservations;
            continue;
        }
        offsets.push_back(observation.seconds - document[observation.wordIndex].startSeconds);
        report.perWord.push_back(
                WordDrift{observation.wordIndex,
                          observation.seconds - document[observation.wordIndex].startSeconds,
                          observation.confidence});
    }

    report.usableObservations = offsets.size();
    if (report.usableObservations < kMinimumObservationsForDrift) {
        // The refusal this function exists for: a median over three observations is not
        // a measurement.
        report.status = DriftStatus::TooFewObservations;
        return report;
    }

    const auto medianOf = [](std::vector<f64> values) {
        const usize middle = values.size() / 2;
        std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(middle),
                         values.end());
        return values[middle];
    };

    report.medianOffsetSeconds = medianOf(offsets);

    std::vector<f64> deviations;
    deviations.reserve(offsets.size());
    for (const f64 offset : offsets) {
        deviations.push_back(std::fabs(offset - report.medianOffsetSeconds));
    }
    report.medianAbsoluteDeviationSeconds = medianOf(std::move(deviations));

    for (const WordDrift& drift : report.perWord) {
        if (std::fabs(drift.offsetSeconds) > std::fabs(report.worstOffsetSeconds)) {
            report.worstOffsetSeconds = drift.offsetSeconds;
            report.worstWordIndex = drift.wordIndex;
        }
    }

    // Document order, so `perWord` is readable next to `words()`.
    std::ranges::sort(report.perWord, {}, &WordDrift::wordIndex);
    report.status = DriftStatus::Ok;
    return report;
}

// ── Serialisation ──

std::expected<std::string, TimingFault> encodeDocument(const LyricTimingDocument& document) {
    for (usize i = 0; i < document.wordCount(); ++i) {
        const TimedWord& word = *document.word(i);
        if (!std::isfinite(word.startSeconds) || !std::isfinite(word.endSeconds)) {
            // TOML can write nan/inf, so refusing is a choice: a timing document holding
            // one is a defect, and persisting it makes the defect durable.
            return std::unexpected(
                    fault(TimingError::NonFiniteTime,
                          "word " + std::to_string(i) + " carries a non-finite time"));
        }
    }
    if (const auto& duration = document.mediaDurationSeconds()) {
        if (!std::isfinite(*duration)) {
            return std::unexpected(
                    fault(TimingError::NonFiniteTime, "media duration is not finite"));
        }
    }

    toml::array wordsArray;
    for (const TimedWord& word : document.words()) {
        wordsArray.push_back(toml::table{{"text", word.text},
                                         {"start_seconds", word.startSeconds},
                                         {"end_seconds", word.endSeconds},
                                         {"pin", std::string(pinSlug(word.pin))}});
    }

    toml::table identity;
    identity.insert("song_id", document.songId());
    identity.insert("title", document.title());
    identity.insert("artist", document.artist());
    // nullopt is an absent key, not a sentinel: a sentinel would have to be a value that
    // cannot be a duration, and the parser would then have to guess which was chosen.
    if (const auto& duration = document.mediaDurationSeconds()) {
        identity.insert("media_duration_seconds", *duration);
    }

    // Every schema v1 key appears in every file, so a diff shows a changed value rather
    // than a vanished key -- and decodeDocument can *require* each one.
    const toml::table root{
            {"schema_major", static_cast<std::int64_t>(kTimingSchemaMajor)},
            {"schema_minor", static_cast<std::int64_t>(kTimingSchemaMinor)},
            {"identity", std::move(identity)},
            {"words", std::move(wordsArray)},
    };

    std::ostringstream stream;
    stream << root;
    if (!stream) {
        return std::unexpected(fault(TimingError::WriteFailed, "TOML stream failed"));
    }
    return stream.str();
}

DocumentDecode decodeDocument(const std::string_view bytes) {
    DocumentDecode out;

    toml::table root;
    try {
        root = toml::parse(bytes);
    } catch (const std::exception& err) {
        // std::exception, not toml::parse_error: on toml++ 3.4.0 a malformed table header
        // (`[a!dio]`) throws a plain std::runtime_error, which the narrow catch in
        // ConfigLoader::load lets escape. A file on disk can be corrupted by anything.
        out.status = DocumentDecode::Status::BadBody;
        out.detail = std::string("TOML body is unreadable: ") + err.what();
        return out;
    }

    const auto major = readVersion(root, "schema_major");
    const auto minor = readVersion(root, "schema_minor");
    if (!major || !minor) {
        // Refused, not defaulted: otherwise a body that lost its version key parses as a
        // valid current document with every field defaulted.
        out.status = DocumentDecode::Status::BadBody;
        out.detail = "schema_major / schema_minor is missing or not a non-negative "
                     "integer; a document that lost its version has lost the fact of "
                     "which schema it was";
        return out;
    }
    out.major = *major;
    out.minor = *minor;

    // Unknown major refused in BOTH directions: reading a v2 file with v1 defaults does
    // not warn, it fabricates, which is worse than a file known to be unreadable.
    if (out.major != kTimingSchemaMajor) {
        out.status = DocumentDecode::Status::UnsupportedVersion;
        out.detail = "schema major " + std::to_string(out.major) + ", this build reads " +
                     std::to_string(kTimingSchemaMajor) +
                     "; refusing rather than substituting defaults for fields it "
                     "does not understand";
        return out;
    }

    const auto wordsNode = root["words"];
    const auto* wordsArray = wordsNode ? wordsNode.as_array() : nullptr;
    if (wordsArray == nullptr) {
        out.status = DocumentDecode::Status::BadBody;
        out.detail = "required array [[words]] is missing or the wrong type; a document "
                     "with a lost word list has lost every correction in it";
        return out;
    }

    std::vector<TimedWord> words;
    words.reserve(wordsArray->size());
    for (const auto& element : *wordsArray) {
        const auto* entry = element.as_table();
        if (entry == nullptr) {
            out.status = DocumentDecode::Status::BadBody;
            out.detail = "a [[words]] element is not a table; skipping it would shorten "
                         "the document silently";
            return out;
        }

        TimedWord word;
        word.text = readString(*entry, "text");
        // start_seconds defaults to 0.0, safe only because the writer's every-key-present
        // rule already established its presence and 0.0 is a legitimate value -- unlike a
        // missing `pin`, where defaulting would release a pin the user set.
        word.startSeconds = readScalar<f64>(*entry, "start_seconds", 0.0);
        word.endSeconds = readScalar<f64>(*entry, "end_seconds", word.startSeconds);

        const std::string slug = readString(*entry, "pin", "none");
        const auto pin = pinFromSlug(slug);
        if (!pin) {
            out.status = DocumentDecode::Status::BadBody;
            out.detail = "word pin '" + slug +
                         "' is not one of none / onset / full; "
                         "defaulting it would silently release a pin";
            return out;
        }
        word.pin = *pin;
        words.push_back(std::move(word));
    }

    LyricTimingDocument document = LyricTimingDocument::adopt(std::move(words));
    if (const auto identityNode = root["identity"]) {
        if (const auto* identity = identityNode.as_table()) {
            document.setSongId(readString(*identity, "song_id"));
            document.setTitle(readString(*identity, "title"));
            document.setArtist(readString(*identity, "artist"));
            if (const auto node = (*identity)["media_duration_seconds"]) {
                if (auto value = node.value<f64>()) {
                    document.setMediaDurationSeconds(*value);
                }
            }
        }
    }

    out.document = std::move(document);
    out.status = DocumentDecode::Status::Ok;
    return out;
}

std::expected<void, TimingFault> saveDocument(const LyricTimingDocument& document,
                                              const fs::path& dest) {
    return encodeDocument(document).and_then(
            [&dest](const std::string& bytes) -> std::expected<void, TimingFault> {
                fs::path tempPath = dest;
                tempPath += ".tmp";

                {
                    std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
                    if (!file) {
                        // A `.tmp` left by an earlier crash would sit here forever
                        // otherwise.
                        std::error_code removeEc;
                        fs::remove(tempPath, removeEc);
                        return std::unexpected(
                                fault(TimingError::WriteFailed,
                                      "could not open " + tempPath.string() + " for writing"));
                    }
                    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                    file.flush();
                    // Read before close: a partially flushed stream renamed over the real
                    // document is the corruption this dance prevents -- a file that parses
                    // with half the words gone.
                    const bool complete = static_cast<bool>(file);
                    file.close();
                    if (!complete) {
                        std::error_code removeEc;
                        fs::remove(tempPath, removeEc);
                        return std::unexpected(fault(TimingError::WriteFailed,
                                                     "failed while writing " + tempPath.string()));
                    }
                }

                flushToDisk(tempPath);

                std::error_code ec;
                if (!replaceFile(tempPath, dest, ec)) {
                    std::error_code removeEc;
                    fs::remove(tempPath, removeEc);
                    return std::unexpected(
                            fault(TimingError::WriteFailed,
                                  "could not replace " + dest.string() + ": " + ec.message()));
                }
                return {};
            });
}

std::expected<LyricTimingDocument, TimingFault> loadDocument(const fs::path& src) {
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        return std::unexpected(fault(TimingError::MissingFile, "no document at " + src.string()));
    }

    std::ifstream file(src, std::ios::binary);
    if (!file) {
        return std::unexpected(fault(TimingError::MissingFile, "could not open " + src.string()));
    }
    const std::string bytes((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());

    const DocumentDecode decoded = decodeDocument(bytes);
    if (!decoded.ok()) {
        const TimingError code = decoded.status == DocumentDecode::Status::UnsupportedVersion
                                         ? TimingError::UnsupportedSchema
                                         : TimingError::MalformedBody;
        return std::unexpected(fault(code, decoded.detail));
    }
    return decoded.document;
}

} // namespace vc::lyricstiming
