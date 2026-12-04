#pragma once
// LoudnessAnalysis.hpp - EBU R128 / ITU-R BS.1770-4 measurement, true peak, LRA,
// and a clipping-safe gain plan. Pure, headless, device-free; no Qt, no I/O.
//
// Offline pass over a decoded buffer: the visualiser path has no level metering,
// and Suno's web player does no normalisation, so a playlist plays at whatever
// level each master arrived at.
//
// K-weighting: BS.1770 tables are for 48 kHz only, so both stages are *derived* at
// any rate from the normative analogue parameters (stage 1 f0=1681.97445, G=3.99984
// dB, Q=0.707175; stage 2 f0=38.13547 Hz, Q=0.500327) through the bilinear
// transform. At 48 kHz that reproduces Table 1 and Table 2 to 9e-16. Derivation is
// pinned by test because a plausible wrong literal is the real failure mode:
// perturbing one coefficient by 1e-4 moves the result 0.005-0.051 LU.
//
// Two conventions that are easy to get wrong, both measured:
//  1. Channel weights sum, they do not average (Table 3, G=1.0). The same signal as
//     a stereo pair reads 10*log10(2) = 3.0103 LU louder than mono; measured
//     -16.983004 LUFS stereo against -23.003604 LUFS mono on a -20 dBFS 1 kHz sine.
//  2. A biquad has memory, so never run an interleaved buffer through one filter --
//     the left sample advances the state the right one reads. Measured cost of that
//     mistake: 0.648226 LU. One state per channel (KWeightingFilter).
//
// Gating (eqs. 5-7): l_j = -0.691 + 10*log10(z_j) over 400 ms blocks, absolute gate
// -70 LUFS, relative gate 10 LU below the gated mean. The 400 ms block is normative,
// the 100 ms stride (75% overlap) is not, and is used because it resolves transients
// a 400 ms stride steps over. Silence needs no special case: z == 0 fails the
// absolute gate. On 4 s tone + 4 s silence, gating moves the answer +1.4613 LU; the
// residual -0.166 LU is the filters' own decay tail, legitimately counted.
// `ungatedLufs` ships next to `integratedLufs` so "gating moved this" is answerable
// and a test can assert gating *happened*.
//
// M and S are the ungated *maxima* over the same block grid (EBU Tech 3341): loudest
// 400 ms block and loudest 3 s window (30 blocks). A peak-hold, so silence cannot
// drag them down; a live meter would consume the block distribution instead.
//
// Surround weighting is deliberately absent, not a gap: kMaxChannels is 2 and
// AudioFrame is stereo-only, so Table 3's surround coefficients would be dead code.
//
// True peak (Annex 2): 4x oversampled, because the sample peak cannot see
// inter-sample overshoot -- cos(pi*f/fs) deficit is 0.019 dB at 1 kHz, 0.301 at 4k,
// 0.688 at 6k, 1.249 at 8k, 3.010 at 12k, 11.740 at 20k. Reporting a sample peak as
// "true peak" would lie exactly where the number matters: "will this clip?".
// 4-phase polyphase Kaiser-windowed sinc, 33 taps per branch (132 MAC/sample).
// Measured: passband 100 Hz-20 kHz within -0.00085..+0.00088 dB; worst 4x estimate
// error -0.00166 dB against the *analytic* oracle (a unit sinusoid reconstructs to
// exactly 1.0), per-branch DC gain 1.0 to 3.2e-8. The oracle is analytic on purpose:
// an earlier broken build was a pure fractional delay -- an allpass, indistinguishable
// from a perfect lowpass by magnitude response alone.
//
// Edges are conservative: the buffer is zero-padded so a hard step at the boundary
// rings, over-reporting by up to 0.778 dB and never under-reporting (a full-scale
// 12 kHz tone reads -3.010300 dBFS sample, +0.778098 dBTP edge-inclusive, +0.000024
// excluding the ramp, where truth is 0.000000). Real programme material starts and
// ends near zero, so the ramp is silent in practice.
//
// Gain: planGain() caps the gain so the post-gain true peak lands on the ceiling and
// reports what it gave up. No limiter, deliberately: a dynamic limiter would make
// the reported integrated/LRA describe a signal that is not what leaves, and it
// changes LRA itself; FFmpeg's loudnorm/alimiter belong on the encode path where a
// filter graph already exists. Default ceiling -1.0 dBTP (Annex 2: a lossy decoder
// can reconstruct above the sample peak), and `limitedByCeiling` lets a UI say
// "-14 would clip; applied +4.2 dB, reaching -17.4 LUFS at -1.0 dBTP".
//
// Targets are an enum, not a constant, because the services disagree: Spotify and
// Amazon -14 LUFS, YouTube ~-14, Apple -16, Deezer -15, EBU R128 broadcast -23.
// Tech 3342's LRA <= 9 LU is reported, not enforced -- refusing a file over its
// producer's dynamics is a product decision, not a DSP one.
//
// Gain is a scalar over PCM: in FFmpeg 9.0.2 `swr_set_volume` no longer exists and
// `rematrix_volume` only applies where rematrixing occurs, so a scalar multiply is
// the only option, and the right place -- one multiply on data that already exists,
// applied before the swr context, exactly testable. `applyGain()` takes a linear
// factor so 0 dB is a structural no-op, and short-circuits anyway: "exactly 1.0f" is
// a property of IEEE 754, "does not touch the buffer" is a property of the function.
// No dither: the destination is f32 throughout, so a gain moves a mantissa and never
// requantises.
//
// Everything above PCM is f64 (a 400 ms block sum is 19200 terms against a 0.01 LU
// budget; f32 has no room). Direct Form I is used because every reference figure
// here was measured against it. Callers must not compare a mono and a stereo
// measurement: AudioFileDecoder duplicates mono at unity rather than -3 dB, so a
// mono file arrives as stereo and reads 3.0103 LU louder -- the swresample rematrix
// trap documented in AudioFileDecoder.hpp, resurfacing as a loudness number.

#include "util/Types.hpp"

#include <expected>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace vc::loudness {

/// Why an analysis could not be produced; named so a caller branches on the class.
enum class LoudnessError : u8 {
    /// Every block below the -70 LUFS gate, so J_g is empty. Silence has no loudness.
    EmptySignal,
    /// Fewer frames than one 400 ms block: no valid integrated loudness exists.
    SignalTooShort,
    /// Not 1 or 2 channels; surround weights are not implemented (AudioFrame is stereo).
    UnsupportedChannelCount,
    /// Outside [kMinSampleRate, kMaxSampleRate]; checked before any state is touched.
    SampleRateOutOfRange,
    /// One NaN poisons every later block, so it is refused rather than averaged.
    NonFiniteInput,
    /// A non-finite or out-of-range gain was requested.
    GainOutOfRange,
};

[[nodiscard]] std::string_view loudnessErrorName(LoudnessError error) noexcept;

// ── K-weighting ──

/// One normalised biquad section (a0 == 1), Direct Form I: BS.1770 Fig. 3.
struct BiquadCoefficients {
    f64 b0{1.0};
    f64 b1{0.0};
    f64 b2{0.0};
    f64 a1{0.0};
    f64 a2{0.0};
};

/// BS.1770-4 Table 1 (spherical-head shelf), derived at `sampleRate`.
[[nodiscard]] std::expected<BiquadCoefficients, LoudnessError>
preFilterCoefficients(f64 sampleRate) noexcept;

/// BS.1770-4 Table 2 (RLB weighting high-pass), derived at `sampleRate`.
[[nodiscard]] std::expected<BiquadCoefficients, LoudnessError>
rlbHighPassCoefficients(f64 sampleRate) noexcept;

/// K-weighting state for one channel. One instance per channel: sharing a recursion
/// across an interleaved buffer is wrong by a measured 0.648226 LU.
class KWeightingFilter {
public:
    KWeightingFilter() = default;

    /// Installs both stages and clears prior state, so a reused instance cannot
    /// splice two signals across a filter's decay.
    void configure(const BiquadCoefficients& preFilter,
                   const BiquadCoefficients& rlbHighPass) noexcept;

    /// One sample. Deliberately not a range: the caller owns the de-interleave,
    /// because that is the step that has to be right.
    [[nodiscard]] f64 process(f64 sample) noexcept;

    void reset() noexcept;

private:
    BiquadCoefficients pre_{};
    BiquadCoefficients rlb_{};

    // BS.1770-4 Fig. 3, Direct Form I, a0 normalised to 1.
    f64 preX1_{0.0};
    f64 preX2_{0.0};
    f64 preY1_{0.0};
    f64 preY2_{0.0};
    f64 rlbX1_{0.0};
    f64 rlbX2_{0.0};
    f64 rlbY1_{0.0};
    f64 rlbY2_{0.0};

    /// Signs applied here, not stored negated, so stored coefficients are the
    /// published ones and a test compares them to Tables 1-2 without a convention.
    static f64 directFormOne(f64 sample, const BiquadCoefficients& coefficients, f64& x1,
                             f64& x2, f64& y1, f64& y2) noexcept;
};

// ── Result ──

/// Everything one measurement produced.
///
/// The peak fields stay separate: `samplePeakDbfs` is the largest f32 sample,
/// `truePeakDbfs` is the 4x estimate and the only one that answers "will this clip".
struct LoudnessAnalysis {
    /// BS.1770 eq. (5): gated programme loudness.
    f64 integratedLufs{0.0};

    /// The same distribution with no gating; makes the gating delta answerable.
    f64 ungatedLufs{0.0};

    /// EBU Tech 3341 max momentary: loudest 400 ms block, ungated.
    f64 maxMomentaryLufs{0.0};

    /// EBU Tech 3341 max short-term: loudest 3 s window, ungated. Never greater
    /// than `maxMomentaryLufs`.
    f64 maxShortTermLufs{0.0};

    /// EBU Tech 3342 s5: 95th minus 10th percentile of gated block loudness.
    /// 0.0 for a steady signal; <= 9 LU is the distribution recommendation.
    f64 loudnessRangeLu{0.0};
    f64 loudnessRangeLowLufs{0.0};
    f64 loudnessRangeHighLufs{0.0};

    /// 4x oversampled peak in dBTP; may exceed 0.
    f64 truePeakDbfs{0.0};
    /// Largest raw sample magnitude in dBFS; never exceeds `truePeakDbfs`.
    f64 samplePeakDbfs{0.0};

    f64 sampleRate{0.0};
    u32 channels{0};
    u64 framesTotal{0};

    /// Blocks the 400 ms/100 ms grid covered.
    u64 blocksConsidered{0};
    /// Blocks that survived both gates.
    u64 blocksGatedIn{0};

    /// The K-weighting actually applied, for diagnostics.
    BiquadCoefficients preFilter{};
    BiquadCoefficients rlbHighPass{};
};

// ── Analysis ──

/// Streaming BS.1770-4 measurement over interleaved f32 PCM.
///
/// Feed frames in order with `push()`, then call `result()` once. Memory is O(1) in
/// signal length apart from the gated distribution (one f64 per 100 ms, because LRA
/// is percentiles over it: 6000 doubles for ten minutes).
///
/// One instance measures one continuous stretch. No public `reset()` on purpose:
/// splicing two files yields a number describing neither, so a caller that wants
/// that uses two instances.
class LoudnessAnalyser {
public:
    static constexpr f64 kMinSampleRate = 8000.0;
    static constexpr f64 kMaxSampleRate = 384000.0;
    static constexpr u32 kMaxChannels = 2;

    /// BS.1770 measurement interval; normative. Also the 3341 momentary window.
    static constexpr f64 kBlockSeconds = 0.400;
    /// Block stride: 75% overlap, which resolves transients a 400 ms stride skips.
    static constexpr f64 kStepSeconds = 0.100;
    /// EBU Tech 3341 short-term window (30 blocks). Both M and S are ungated maxima.
    static constexpr f64 kShortTermSeconds = 3.000;
    /// BS.1770 eq. (7): the absolute gate.
    static constexpr f64 kAbsoluteGateLufs = -70.0;
    /// BS.1770 eq. (6): relative gate offset below the gated mean.
    static constexpr f64 kRelativeGateOffsetLu = 10.0;
    /// Eq. (2)'s -0.691, exposed because it is the easiest term to drop.
    static constexpr f64 kLoudnessOffset = -0.691;
    /// BS.1770 Table 3: G_L = G_R = 1.0.
    static constexpr f64 kChannelWeight = 1.0;

    LoudnessAnalyser();
    ~LoudnessAnalyser();

    LoudnessAnalyser(const LoudnessAnalyser&) = delete;
    LoudnessAnalyser& operator=(const LoudnessAnalyser&) = delete;
    LoudnessAnalyser(LoudnessAnalyser&&) noexcept;
    LoudnessAnalyser& operator=(LoudnessAnalyser&&) noexcept;

    /// Selects rate and channels; must precede the first `push()`. The rate is a
    /// double because the filters derive coefficients from it -- rounding it first
    /// is a silent level error.
    void configure(f64 sampleRate, u32 channels) noexcept;

    /// Consumes interleaved frames. `frames` counts frames, not samples.
    ///
    /// Returns false once a non-finite sample is seen (the instance is then poisoned
    /// and `result()` reports `NonFiniteInput`), when never configured, or when
    /// `interleaved` is shorter than `frames * channels`; in the last two nothing was
    /// consumed.
    ///
    /// Not `noexcept`: it appends to the gated distribution, which allocates once per
    /// 100 ms. Hiding an out-of-memory condition behind noexcept would terminate.
    [[nodiscard]] bool push(std::span<const f32> interleaved, usize frames);

    /// The measurement. Must be called once.
    ///
    /// Completes the true-peak filter's ring-down across kTruePeakTapsPerPhase-1
    /// frames of trailing silence: a file is followed by silence in any real
    /// playback, and excluding it would under-report.
    [[nodiscard]] std::expected<LoudnessAnalysis, LoudnessError> result();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ── Gain planning ──

/// Where to aim. An enum because the services disagree.
enum class LoudnessTarget : u8 {
    /// -14 LUFS: Spotify, Amazon Music, roughly YouTube.
    StreamingMinus14,
    /// -16 LUFS: Apple Music.
    AppleMusicMinus16,
    /// -23 LUFS: EBU R128 / Tech 3342 broadcast reference.
    BroadcastR128Minus23,
    /// Whatever the caller wants; no standard applies.
    Custom,
};

[[nodiscard]] std::string_view loudnessTargetName(LoudnessTarget target) noexcept;

/// The integrated loudness a named target asks for, in LUFS.
[[nodiscard]] f64 loudnessTargetLufs(LoudnessTarget target) noexcept;

/// Gain beyond this is refused: a -60 dBTP track has that noise floor, and raising
/// it to the ceiling amplifies the floor into audible hiss. 24 dB is the largest
/// correction a real mastering chain attempts.
inline constexpr f64 kMaxGainDb = 24.0;

/// Default delivery ceiling. Not 0: Annex 2 exists because a lossy decoder can
/// reconstruct above the sample peak, so 0 dBFS can still clip on playback.
inline constexpr f64 kDefaultCeilingDbtp = -1.0;

/// What a gain would cost in true peak and what it would actually achieve.
///
/// `appliedGainDb` and `resultingLufs` are honest; `requestedGainDb` may not be
/// achievable.
struct GainPlan {
    /// Target minus measured.
    f64 requestedGainDb{0.0};
    /// What to apply, after the ceiling and maximum-gain bounds.
    f64 appliedGainDb{0.0};

    /// `integratedLufs + appliedGainDb`.
    f64 resultingLufs{0.0};
    /// `truePeakDbfs + appliedGainDb`.
    f64 resultingTruePeakDbtp{0.0};

    f64 targetLufs{0.0};
    f64 ceilingDbtp{0.0};

    /// The ceiling bound the gain. Check first: the number on screen is not the one
    /// the user gets.
    bool limitedByCeiling{false};
    /// `kMaxGainDb` bound the gain instead.
    bool gainClampedToMaximum{false};
    /// The signal already exceeds the ceiling at unity gain, so this plan
    /// attenuates. Only a limiter can fix that, and there is none here.
    bool alreadyOverCeiling{false};
};

/// Computes a gain plan. Pure: no I/O, no state.
[[nodiscard]] std::expected<GainPlan, LoudnessError>
planGain(const LoudnessAnalysis& analysis, f64 targetLufs,
         f64 ceilingDbtp = kDefaultCeilingDbtp);

/// `planGain` against a named target.
[[nodiscard]] std::expected<GainPlan, LoudnessError>
planGain(const LoudnessAnalysis& analysis, LoudnessTarget target,
         f64 ceilingDbtp = kDefaultCeilingDbtp);

// ── Gain application ──

/// dB to linear f32 factor. Exactly 1.0f for exactly 0.0, which is what makes a
/// 0 dB application a structural no-op. `GainOutOfRange` for non-finite input or
/// |db| > 200 (f32 overflows near 192 dB).
[[nodiscard]] std::expected<f32, LoudnessError> linearGainFromDb(f64 decibels) noexcept;

/// Multiplies every sample by `linearGain`, in place.
///
/// Bit-exact at 1.0f (sign of zero, infinities, quiet NaN included) and it
/// short-circuits rather than relying on that, so the guarantee belongs to the
/// function, not to IEEE 754 multiplication.
[[nodiscard]] std::expected<void, LoudnessError>
applyGain(std::span<f32> interleaved, f32 linearGain) noexcept;

/// `applyGain` with the factor derived from decibels; not bit-exactly testable away
/// from 0 dB because `pow` is not exact. Callers needing exactness take a linear
/// factor.
[[nodiscard]] std::expected<void, LoudnessError> applyGainDb(std::span<f32> interleaved,
                                                            f64 decibels) noexcept;

// ── True-peak filter, exposed for inspection ──

/// 4x oversampling. Annex 2 requires at least 4.
inline constexpr u32 kOversamplingFactor = 4;
/// Taps per polyphase branch; 132 MAC per input sample per channel.
inline constexpr usize kTruePeakTapsPerPhase = 33;

/// The filter, for a test or diagnostics. Rows are the four phases, in the same f32
/// values the analyser uses, promoted without rounding.
///
/// g_p[i] = sinc(i + p/4) with a Kaiser window (beta = 8) about each branch centre,
/// normalised so each branch sums to 1. No cutoff tilt: measured worst-case estimate
/// error was -2.889 dB at cutoff 0.90 against -0.00166 dB at 1.00, because a tilted
/// cutoff rolls the passband off and the shortfall *is* an under-read peak.
[[nodiscard]] std::span<const f64> truePeakPhase(u32 phase) noexcept;

/// Worst passband (100 Hz-20 kHz) magnitude deviation in dB: 0.00088. Exposed so the
/// filter is checkable without synthesising 96 kHz of audio.
[[nodiscard]] f64 truePeakPassbandWorstDeviationDb() noexcept;

} // namespace vc::loudness
