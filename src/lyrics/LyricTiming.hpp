#pragma once
// LyricTiming.hpp - an editable, anchored word-timing document: the correction half
// of the karaoke feature. Pure, headless, device-free, Qt-free by design.
//
// The tree can render word timings and cannot fix one: LyricsData carries Suno's
// captured per-word times, LyricsExport writes them as ASS \kf tags, and there is no
// editor. Captured timings always drift against a re-encoded local file (container,
// encoder delay and trim change, and the error is not constant across the track).
//
// Precision: every time here is f64 where LyricsData is f32. The arithmetic is a
// single affine map evaluated once per word, never a running accumulation, so the
// error after a three-minute document is one multiply-add rather than two hundred.
// Narrowing to f32 happens once, at the LyricsData boundary, so this layer is the
// authority on timing and not a view over LyricsData's fields.
//
// Reflow model: between two anchors the old timeline maps onto the new one linearly;
// outside the outermost anchors nothing moves. A word at distance d from the span's
// left anchor moves by d * (ratio - 1), so weighting is automatic -- no syllable
// counter, exactly invertible, verifiable by hand.
//   - Least-squares + smoothness penalty is rejected: lambda has no physical meaning,
//     cannot be derived by hand, and the plain sum((t - t0)^2) term drives the answer
//     toward "move nothing", so the result is an artefact of lambda.
//   - Syllable-weighted distribution needs a syllable counter the tree does not have;
//     a wrong count silently distorts the whole span instead of failing.
//   - Affine rescaling is the cost accepted: inside a span, a held vowel and a
//     consonant cluster get the same proportional treatment.
//
// Consequence of the outside-anchors rule: with one anchor a pin moves exactly one
// word, because the alternative claims every word the user never looked at is wrong
// by the same amount. nudgeRipple is the operation that does assert it, and its name
// says so. removeAnchor on the outermost anchor changes no time at all -- it restores
// freedom. A pin can leave the pinned word overlapping a neighbour: the map is
// monotone so it cannot reorder, and checkPlausibility reports the overlap rather than
// dragging unproven words around.
//
// A pin fixes the word's onset and sets its offset to oldOffset + (newOnset -
// oldOnset), keeping its duration: with the span's right end identity, mapping the
// offset while moving the last anchor later would leave the word ending before it
// starts.
//
// One constraint class, deliberately: a nudge promotes the word to Pin::Full. A
// separate "user nudged" flag would mean two competing notions of what is fixed, and a
// later pin would rescale through a nudge and undo it.
//
// Undo stores whole word-vector snapshots rather than inverse commands: a reflow is
// not cheaply invertible once later pins exist, and a wrong inverse corrupts the
// document. Measured: sizeof(TimedWord) is 56 bytes, so 200 words cost ~11 KB per step
// and kMaxUndoDepth 128 caps history at ~1.4 MB -- cheap for an undo that cannot be
// subtly wrong.
//
// Deliberately not done here: no conversion to/from LyricsData (f32 would narrow a
// value this file keeps exact, the flat word list has no line structure to align on,
// and the caller that needs it is a QML bridge with its own owner -- words() is a span
// so that bridge can be written without guessing), and no drift measurement against
// real audio (see measureDrift).

#include "util/Types.hpp"

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc::lyricstiming {

// ── Pins ──

/// What the user has vouched for about one word. Closed and small on purpose: an
/// unbounded set of "how pinned is this" values is a set of untested modes.
enum class Pin : u8 {
    /// Free: mapped by whatever span reflow governs it.
    None,
    /// The onset is fixed; a reflow map node that moves only through an explicit
    /// re-pin. Produced by pinAnchor.
    Onset,
    /// Onset and offset fixed. Produced by every nudge*, and the only way a
    /// translation survives a later reflow.
    Full,
};

/// One word's timing, in seconds from the start of the track.
struct TimedWord {
    std::string text;
    f64 startSeconds{0.0};
    f64 endSeconds{0.0};
    Pin pin{Pin::None};

    /// The onset this word had when adopted or decoded -- the domain the current pin
    /// targets are expressed against.
    ///
    /// Load-bearing. reflow rebuilds its span map from scratch, and a previous reflow
    /// already MOVED the document, so reading the "before" onset from the live values
    /// made the slope wrong for every free word. Measured on a 9-word 0.25 s grid,
    /// pinning word 1 to 0.5625 then word 8 to 4.0625: original onsets give slope 2.0
    /// and word 2 -> 1.0625; reading the shifted document gave slope 56/27 and word 2
    /// -> 0.951388889, a plausible-looking wrong number. The model is a function of
    /// (original positions, current anchor targets), never of its own output, which is
    /// what makes progressive pinning converge on the same answer as pinning the outer
    /// anchors first.
    f64 baseStartSeconds{0.0};

    /// The pristine DURATION. Neither half derives from the other after the fact:
    /// rigid translation is end = start + duration, and once a reflow has moved
    /// endSeconds the live duration is the reflowed one, so re-pinning compounds the
    /// old correction into the length. Measured: re-pinning word 1 grew its duration to
    /// 0.3125 from 0.1875.
    ///
    /// NEVER written by an edit; startSeconds/endSeconds are live, this pair is the
    /// datum they are measured from.
    f64 baseEndSeconds{0.0};
};

// ── Errors ──

/// Why an edit or a file operation was refused. Named so callers branch on the class;
/// every entry is a refusal the caller can act on differently.
enum class TimingError : u8 {
    /// Past the end of the document. Never clamped -- a clamped index silently
    /// corrects a different word than the caller named.
    IndexOutOfRange,
    /// A NaN or infinity arrived as a time; a NaN names no instant and folding it to
    /// zero would fabricate one.
    NonFiniteTime,
    /// A time before 0.0.
    NegativeTime,
    /// The pin would land at or before the previous anchor or at or after the next;
    /// this is what keeps anchors ordered and the map monotone.
    WouldCrossAnchor,
    /// removeAnchor on a word that is not anchored.
    NotAnchored,
    /// A nudge of exactly zero, so the caller can skip the history entry -- a QML
    /// animated property reports its starting value as a change.
    ZeroNudge,
    /// Nothing to undo / nothing to redo.
    NothingToUndo,
    NothingToRedo,
    /// A schema major this build does not implement, refused in **both** directions:
    /// reading a v2 file with v1 defaults does not warn, it fabricates.
    UnsupportedSchema,
    /// Not a timing document, or a required key is missing.
    MalformedBody,
    /// The document cannot be written, or the file cannot be opened.
    WriteFailed,
    MissingFile,
};

[[nodiscard]] std::string_view timingErrorName(TimingError error) noexcept;

/// An error code for branching plus the detail a human should see.
struct TimingFault {
    TimingError code{TimingError::IndexOutOfRange};
    std::string detail;

    [[nodiscard]] std::string describe() const {
        return std::string(timingErrorName(code)) + ": " + detail;
    }
};

// ── Edit outcomes ──

/// What a reflow actually did.
///
/// `movedWords` counts **free** words (Pin::None) whose onset or offset changed; the
/// offset counts because a word whose end slid is visibly different. Anchored words are
/// excluded -- a span cannot move an anchor, and an anchored word's own offset shift is
/// the rigid translation of its pin, reported as `deltaSeconds`.
struct ReflowOutcome {
    /// Signed change in the pinned word's onset. Zero is legitimate: pinning a word
    /// where it already is establishes an anchor without moving anything.
    f64 deltaSeconds{0.0};
    usize movedWords{0};
};

/// What a nudge actually did, after neighbour clamping.
///
/// Both values are named because they can differ, and a UI showing only the request
/// would claim a correction it did not apply.
struct NudgeOutcome {
    f64 requestedSeconds{0.0};
    f64 appliedSeconds{0.0};
    usize movedWords{0};
    /// The request was pulled back because it would have crossed a neighbour.
    bool clamped{false};
};

// ── The document ──

/// The kinds of edit a history entry can record.
///
/// `Interaction` is a sentinel **no single edit produces**: it labels the entry a
/// bracketed gesture collapses into, so a later merge recognises an open bracket, and
/// its presence in undo_ is the test for "the last entry is still open".
enum class EditKind : u8 {
    Pin,
    Unpin,
    Nudge,
    Interaction,
};

[[nodiscard]] std::string_view editKindName(EditKind kind) noexcept;

/// Undo steps retained. Memory-bound, not usefulness-bound: 128 steps of a 200-word
/// document is about 1.4 MB.
inline constexpr usize kMaxUndoDepth = 128;

/// An ordered set of word timings with user anchors and a real undo history.
///
/// Not copy-cheap: the history is part of the object. Move it; do not copy it.
class LyricTimingDocument {
public:
    LyricTimingDocument() = default;

    /// Adopt a word list **verbatim**: no validation, no reflow, no history.
    ///
    /// This is the import path -- a captured document is exactly what the capture
    /// said, including what is wrong with it. checkPlausibility is how you find out,
    /// and refusing to import would lock out the document most in need of correction.
    [[nodiscard]] static LyricTimingDocument adopt(std::vector<TimedWord> words);

    // ── identity ──
    // Not part of the undo history: the stack snapshots word timings only. Set at
    // construction and treat as metadata afterwards.

    [[nodiscard]] const std::string& songId() const noexcept { return songId_; }
    void setSongId(std::string value) noexcept { songId_ = std::move(value); }
    [[nodiscard]] const std::string& title() const noexcept { return title_; }
    void setTitle(std::string value) noexcept { title_ = std::move(value); }
    [[nodiscard]] const std::string& artist() const noexcept { return artist_; }
    void setArtist(std::string value) noexcept { artist_ = std::move(value); }
    /// Length of the audio this document is timed against, when known. nullopt
    /// disables the BeyondDocumentEnd rule rather than guessing a length that would
    /// flag every later word.
    [[nodiscard]] const std::optional<f64>& mediaDurationSeconds() const noexcept {
        return mediaDurationSeconds_;
    }
    void setMediaDurationSeconds(std::optional<f64> value) noexcept {
        mediaDurationSeconds_ = value;
    }

    // ── words ──

    [[nodiscard]] std::span<const TimedWord> words() const noexcept { return words_; }
    [[nodiscard]] usize wordCount() const noexcept { return words_.size(); }
    /// Null when out of range; const-only, because nothing mutates a word in place
    /// except through an undoable edit.
    [[nodiscard]] const TimedWord* word(usize index) const noexcept {
        return index < words_.size() ? &words_[index] : nullptr;
    }
    /// Number of pinned words: a UI wants to warn when a correction tool has 200
    /// anchors in a 200-word document.
    [[nodiscard]] usize anchorCount() const noexcept;

    // ── edits ──

    /// Pin `index`'s onset to `seconds` and reflow the span it now shares with its
    /// neighbouring anchors. The word's offset becomes oldOffset + delta, keeping its
    /// duration.
    ///
    /// Refused when `seconds` would cross a neighbouring anchor, which keeps the anchor
    /// list ordered and the map monotone; clampPin is the slider companion. A zero
    /// delta is **not** refused -- pinning where the word already is adds evidence
    /// without changing anything.
    [[nodiscard]] std::expected<ReflowOutcome, TimingFault> pinAnchor(usize index, f64 seconds);

    /// Release the pin on `index` and reflow the merged span.
    ///
    /// On the document's outermost anchor this moves no time at all: releasing the last
    /// node leaves the map's unbounded tail with nothing to interpolate against, so the
    /// word keeps its position and becomes free to move on the next pin.
    [[nodiscard]] std::expected<ReflowOutcome, TimingFault> removeAnchor(usize index);

    /// Move one word alone, rigidly, preserving its duration.
    ///
    /// The recommended authority: the only scope whose effect a user can verify by
    /// hearing the corrected word once. The delta is clamped so the word cannot cross
    /// its neighbours (previous.end - start, next.start - end) and `clamped` reports it.
    /// The word becomes Pin::Full, so a later reflow cannot rescale through it.
    [[nodiscard]] std::expected<NudgeOutcome, TimingFault> nudgeWord(usize index, f64 deltaSeconds);

    /// Move `[first, last]` inclusive, rigidly, as one undo step.
    ///
    /// The "whole line" authority. This layer has no line structure, so bounds come from
    /// the caller that does -- LyricsData already has the line breaks, and duplicating
    /// them here would be a second thing to keep in step.
    [[nodiscard]] std::expected<NudgeOutcome, TimingFault> nudgeRange(usize first, usize last,
                                                                      f64 deltaSeconds);

    /// Move `index` and **every word after it**, rigidly.
    ///
    /// The global authority, for "this whole section is late". Every moved word becomes
    /// Pin::Full, so later pins in that region re-pin rather than reflow -- the
    /// conservative direction, and removeAnchor on the tail restores freedom.
    [[nodiscard]] std::expected<NudgeOutcome, TimingFault> nudgeRipple(usize index,
                                                                       f64 deltaSeconds);

    /// The nearest admissible pin time for `index`, for a UI that clamps rather than
    /// refuses.
    ///
    /// Clamps into the **open** interval between neighbouring anchors using
    /// std::nextafter, so the result is one representable step inside the bound --
    /// equal would be refused by pinAnchor. Returns 0.0 for an out-of-range index or
    /// a non-finite proposal.
    [[nodiscard]] f64 clampPin(usize index, f64 proposedSeconds) const noexcept;

    // ── history ──
    // Two mechanisms, because a drag needs both.

    /// Open an interaction: everything edited until endInteraction() is **one** undo
    /// step, whatever its size or duration.
    ///
    /// Explicit rather than inferred -- this layer has no opinion about what a drag is,
    /// and a time-window heuristic mis-splits a slow deliberate drag and merges two fast
    /// ones. QML calls this on press and endInteraction() on release. Reentrant: a
    /// counter, not a flag, so a nested bracket cannot end the outer one.
    void beginInteraction(std::string_view label);
    void endInteraction() noexcept;

    /// Break the implicit coalescing chain without ending an interaction.
    void commit() noexcept;

    [[nodiscard]] bool canUndo() const noexcept { return !undo_.empty(); }
    [[nodiscard]] bool canRedo() const noexcept { return !redo_.empty(); }
    [[nodiscard]] usize undoDepth() const noexcept { return undo_.size(); }
    [[nodiscard]] usize redoDepth() const noexcept { return redo_.size(); }
    [[nodiscard]] const std::string& interactionLabel() const noexcept { return interactionLabel_; }

    /// Restore the document bit-for-bit: snapshots are stored verbatim, never
    /// re-derived through an accumulator, and the test asserts it with std::bit_cast.
    [[nodiscard]] std::expected<void, TimingFault> undo();
    [[nodiscard]] std::expected<void, TimingFault> redo();
    void clearHistory() noexcept;

private:
    /// What a history entry coalesces on.
    struct EditStamp {
        EditKind kind{EditKind::Pin};
        usize target{0};

        [[nodiscard]] bool operator==(const EditStamp&) const noexcept = default;
    };

    struct Entry {
        EditStamp stamp;
        /// The state to restore: *before* the edit for undo_, *after* for redo_.
        std::vector<TimedWord> before;
    };

    [[nodiscard]] std::optional<usize> prevAnchorIndex(usize index) const noexcept;
    [[nodiscard]] std::optional<usize> nextAnchorIndex(usize index) const noexcept;

    /// Rewrite `candidate` with the reflow map applied and report what moved.
    ///
    /// The map comes from both lists: node values from `candidate`, domain from `old`.
    /// One list alone would make the freshly pinned word's new onset look original and
    /// collapse its span to zero width. Call exactly once per edit, before any other
    /// mutation.
    [[nodiscard]] ReflowOutcome applyReflow(const std::vector<TimedWord>& old,
                                            std::vector<TimedWord>& candidate) const;

    void pushEdit(EditKind kind, usize target, std::vector<TimedWord> before);

    std::vector<TimedWord> words_;
    std::string songId_;
    std::string title_;
    std::string artist_;
    std::optional<f64> mediaDurationSeconds_;

    std::vector<Entry> undo_;
    std::vector<Entry> redo_;
    /// The stamp an implicit merge would extend. Cleared by undo, redo and commit --
    /// merging into the entry a restore just popped would land the next edit's
    /// pre-image two steps back.
    std::optional<EditStamp> chain_;
    usize interactionDepth_{0};
    std::string interactionLabel_;
};

// ── Physiological plausibility ──

/// The ASS format's own quantum. LyricsExport::assEventText floors a \kf tag at one
/// centisecond ("\kf0 is a degenerate tag that makes renderers flash the syllable"), so
/// a shorter word **cannot be represented at all**.
inline constexpr f64 kAssCentisecondSeconds = 0.01;

/// One rendered frame at the default 60 fps. LyricsData::getProgress is sampled once
/// per frame, so a shorter word never *sweeps* -- it snaps lit. A different floor from
/// the format quantum: a 12 ms word survives toAssDocument exactly and is invisible in
/// the app.
inline constexpr f64 kSubFrameSeconds = 1.0 / 60.0;

/// Overlap worth reporting: 40 ms, four times the format quantum, so sub-quantum
/// overlap is arithmetic noise rather than a fact about the audio. Reported as a
/// **warning**, not a violation -- two voices genuinely overlap in this genre.
inline constexpr f64 kOverlapToleranceSeconds = 0.04;

/// A word this many times the document's median is an outlier.
///
/// Self-calibrating on purpose: an absolute speech-rate ceiling would need a measured
/// figure for sung English that does not exist here, and would be wrong at both ends (a
/// 4 s melisma is correct, a 90 ms word in a fast passage is correct). Sung durations
/// are heavily right-skewed with a thin tail, so a ratio to the median separates "held
/// on purpose" from "an instrumental gap got assigned to a word".
inline constexpr f64 kDurationOutlierFactor = 8.0;

/// Words needed before the median is worth computing; a three-word line has none.
inline constexpr usize kMinWordsForDurationMedian = 8;

/// What is wrong with a timing, independent of *where*.
enum class ViolationKind : u8 {
    /// NaN or infinite. Every numeric rule is meaningless after this, so the word is
    /// reported alone and skipped.
    NonFiniteTime,
    /// A time before 0.0.
    NegativeTime,
    /// endSeconds < startSeconds.
    NegativeDuration,
    /// Shorter than kAssCentisecondSeconds: not representable in the output.
    SubQuantumDuration,
    /// Shorter than kSubFrameSeconds: representable, but never visible sweeping.
    SubFrameDuration,
    /// Word i + 1 starts before word i starts.
    OutOfOrderStart,
    /// Word i + 1 starts before word i ends by more than the tolerance.
    Overlap,
    /// Duration exceeds kDurationOutlierFactor times the document median.
    DurationOutlier,
    /// The word ends after the declared media duration.
    BeyondDocumentEnd,
};

[[nodiscard]] std::string_view violationKindName(ViolationKind kind) noexcept;

/// `Violation`: the data cannot be what it claims. `Warning`: it can, but a human
/// should look.
enum class Severity : u8 {
    Violation,
    Warning,
};

/// Sentinel for PlausibilityFinding::otherIndex on a per-word rule.
inline constexpr usize kNoSecondWord = static_cast<usize>(-1);

/// One thing worth telling the user about one word.
struct PlausibilityFinding {
    ViolationKind kind{ViolationKind::NonFiniteTime};
    Severity severity{Severity::Violation};
    /// The word the finding is about; for a pairwise rule, the *earlier* word.
    usize wordIndex{0};
    /// The second word of a pairwise rule; kNoSecondWord otherwise.
    usize otherIndex{kNoSecondWord};
    /// The offending quantity: duration, overlap, or the time itself.
    f64 measured{0.0};
    /// The threshold compared against, so a UI can say "0.030 s, limit 0.010 s"
    /// without knowing the constants.
    f64 limit{0.0};
};

/// Everything checkPlausibility found, ordered by word index then rule order.
struct PlausibilityReport {
    std::vector<PlausibilityFinding> findings;

    [[nodiscard]] usize violationCount() const noexcept;
    [[nodiscard]] usize warningCount() const noexcept;
    /// True when nothing of Severity::Violation was found. Warnings do not make a
    /// document unusable -- a real vocal double is a warning, not a fault.
    [[nodiscard]] bool ok() const noexcept { return violationCount() == 0; }
    [[nodiscard]] bool empty() const noexcept { return findings.empty(); }
    /// Whether any finding of this kind is present.
    [[nodiscard]] bool has(ViolationKind kind) const noexcept;
};

/// Check a word list against the limits above.
///
/// Pure: a free function over a span, so it works on a candidate list before it is
/// committed. These rules are deliberately *not* a drift measurement.
///
/// nullopt mediaDurationSeconds means "unknown" and disables BeyondDocumentEnd rather
/// than guessing.
[[nodiscard]] PlausibilityReport
checkPlausibility(std::span<const TimedWord> words,
                  std::optional<f64> mediaDurationSeconds = std::nullopt);

// ── Drift ──

/// Observations below this confidence are discarded rather than averaged in. The
/// number is a judgement (0.2-confidence guesses are right often enough to be
/// useless); what makes it defensible is `rejectedObservations`, so a caller can see
/// how much evidence was cut.
inline constexpr f64 kMinimumAlignmentConfidence = 0.5;

/// One word, as an external analyser believes it was sung.
///
/// **The producer does not exist yet** -- see measureDrift.
struct AlignedWord {
    /// Index into the document. Out of range is a *refusal*, not a discard: the producer
    /// and the document disagree about what the words are, and averaging a subset would
    /// describe the wrong document.
    usize wordIndex{0};
    f64 seconds{0.0};
    /// [0, 1], as the producer reports it.
    f64 confidence{0.0};
};

enum class DriftStatus : u8 {
    /// A usable number was produced.
    Ok,
    /// The document is empty.
    NoWords,
    /// Fewer than kMinimumObservationsForDrift survived the confidence cut.
    TooFewObservations,
    /// An observation named a word index the document does not have.
    IndexOutOfRange,
};

[[nodiscard]] std::string_view driftStatusName(DriftStatus status) noexcept;

/// Offsets below this are indistinguishable from "already aligned". 20 ms is a judgement
/// about what a viewer perceives in a karaoke highlight, not a measurement.
inline constexpr f64 kAlignedWithinSeconds = 0.020;

/// Observations required before a drift figure means anything.
inline constexpr usize kMinimumObservationsForDrift = 8;

struct WordDrift {
    usize wordIndex{0};
    /// `observed - document`, signed: "300 ms late" and "300 ms early" are different
    /// problems with different fixes.
    f64 offsetSeconds{0.0};
    f64 confidence{0.0};
};

struct DriftReport {
    DriftStatus status{DriftStatus::NoWords};

    usize usableObservations{0};
    /// Discarded for being below kMinimumAlignmentConfidence, so the cut is visible.
    usize rejectedObservations{0};

    /// Signed median offset, not the mean: a few catastrophically wrong words should
    /// move the report of a problem, not the summary of one.
    f64 medianOffsetSeconds{0.0};
    /// Median absolute deviation, so "everything is 200 ms late" and "half is fine and
    /// half is a second out" are distinguishable.
    f64 medianAbsoluteDeviationSeconds{0.0};
    /// Largest |offset|, signed.
    f64 worstOffsetSeconds{0.0};
    usize worstWordIndex{0};

    /// Populated in document order.
    std::vector<WordDrift> perWord;

    [[nodiscard]] bool ok() const noexcept { return status == DriftStatus::Ok; }
};

/// Compare a timing document against an external analyser's per-word alignment.
///
/// This cannot be computed honestly without an aligner, and is not faked. Drift against
/// a re-encoded file needs decoding (available: AudioFileDecoder), onset detection
/// (available in principle), and **assignment of onsets to words** -- the wall. That is
/// either forced alignment, which needs an acoustic model and a multi-hundred-megabyte
/// dependency, or "the Nth onset is the Nth word", which is precisely wrong where it
/// matters: a melisma is one onset and five words, a rap passage has fewer onsets than
/// words. Any number produced without one is a fabricated correlation score, and a
/// fabricated drift number in a tool about honest timing is worse than none.
///
/// So this defines the interface and refuses to guess: pure over the document and the
/// analyser's output, so a real aligner is a one-line call and nothing here changes.
/// kMinimumObservationsForDrift exists because a median over three observations is not
/// a measurement.
///
/// What it does report is the shape of the disagreement -- signed median, spread, worst
/// word -- which answers "is the whole track late, or is one word wrong".
[[nodiscard]] DriftReport measureDrift(std::span<const TimedWord> document,
                                       std::span<const AlignedWord> observed);

// ── Serialisation ──

/// Bumped for a breaking change to the field set or its meaning.
inline constexpr u32 kTimingSchemaMajor = 1;
/// Bumped for an **additive** change only: a minor bump may add a key with a documented
/// default, never remove, rename or redefine one. That is what makes tolerating an
/// unknown minor sound.
inline constexpr u32 kTimingSchemaMinor = 0;
/// Sidecar extension, distinct from DownloadQueue's .part ("being written now") and
/// RenderJob's .chadrjob: .chadtiming is what is left behind afterwards.
inline constexpr const char* kTimingSuffix = ".chadtiming";

/// The document as TOML bytes.
///
/// Refuses a document holding a non-finite time: TOML can express nan/inf, but a timing
/// document containing one is a defect and persisting it would hand a renderer a value
/// it cannot use.
///
/// The round trip is exact and checkable: toml++ prints a double with
/// max_digits10 (17 significant digits, enough to name any double uniquely) and imbues
/// std::locale::classic(), so no locale can turn the separator into a comma.
/// (impl/print_to_stream.inl, toml++ 3.4.0; its std::to_chars path is compiled out for
/// every GCC and Clang.) tests/unit/lyrics/test_LyricTiming.cpp pins it with std::bit_cast.
[[nodiscard]] std::expected<std::string, TimingFault>
encodeDocument(const LyricTimingDocument& document);

struct DocumentDecode {
    enum class Status : u8 {
        Ok,
        /// Not a timing document, or a key required by schema v1 is missing.
        BadBody,
        /// A schema major this build does not implement, refused in **both**
        /// directions: v1 is the first version, so there is nothing to migrate from and
        /// "0" is not a legacy value to paper over.
        UnsupportedVersion,
    };

    Status status{Status::BadBody};
    u32 major{0};
    u32 minor{0};
    std::string detail;
    LyricTimingDocument document;

    [[nodiscard]] bool ok() const noexcept { return status == Status::Ok; }
};

/// Parse TOML bytes into a document. Pure, so a test can hand it a truncated body or a
/// bumped version key directly.
///
/// The version key is *required* rather than defaulted. RenderJob prefixes an 8-byte
/// binary header because toml::table is a sorted map with no reliable first byte, so a
/// body that lost its version key parses as a valid current-version file with every
/// field defaulted. A timing document cannot pay for a header and does not need one:
/// every key of schema v1 is written in every file and required on read, so `[[words]]`
/// and both version keys are refused when absent. Consequence: a minor bump may only add
/// a key that carries a documented default.
[[nodiscard]] DocumentDecode decodeDocument(std::string_view bytes);

/// Write `document` to `dest` atomically.
///
/// Write temp, flush, check the stream, close, fsync, rename -- the sequence
/// ConfigLoader::save established and writeReceipt mirrors. A half-written timing
/// document would parse as a real document with half the words gone.
[[nodiscard]] std::expected<void, TimingFault> saveDocument(const LyricTimingDocument& document,
                                                            const fs::path& dest);

/// Read a document back, refusing rather than defaulting anything.
[[nodiscard]] std::expected<LyricTimingDocument, TimingFault> loadDocument(const fs::path& src);

} // namespace vc::lyricstiming
