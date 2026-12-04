#pragma once
/**
 * @file ResamplerEngine.hpp
 * Choose libswresample's engine, observably.
 *
 * FFmpeg 9.0.2 / libswresample 7.1.102 expose no `swr_set_engine` (only the
 * `SwrEngine` enum), so the engine is chosen through AVOptions:
 * `av_opt_set(ctx, "engine", "soxr", 0)`.
 *
 * Two independent gates. libsoxr being installed says nothing about whether the
 * linked libswresample was built `--enable-libsoxr`; without that the `engine`
 * option does not exist, `av_opt_set` returns AVERROR_OPTION_NOT_FOUND
 * (-1414549496) and `swr_init` still succeeds on SWR_ENGINE_SWR. Degradation is
 * free and non-fatal, but only a caller that checks the return sees it.
 *
 * No configure-time `#if` on soxr, on purpose: the probe cannot see this
 * FFmpeg's configuration, and gating the attempt out would make the success case
 * untestable on a machine without soxr. `CHADVIS_USE_SOXR_ENGINE` is a manual
 * A/B off-switch and means "do not try", never "it will work".
 *
 * Where it matters: AudioFileDecoder really rate-converts (8 kHz / 44.1 kHz ->
 * 48 kHz); the recorder's own context converts to whatever rate the queue
 * reports (T0153), not to `settings.audio.sampleRate`.
 */

#include "util/Types.hpp"

#include <optional>
#include <string>
#include <string_view>

/// FFmpeg's `struct SwrContext`, forward-declared to keep FFmpeg out of this
/// header. At global scope: inside `namespace vc` it would declare an unrelated
/// `vc::SwrContext` and every call below would fail to convert.
struct SwrContext;

namespace vc {

/// Which resampling engine a context will run on.
enum class ResamplerEngine : u8 {
    /// `SWR_ENGINE_SWR` — libswresample's own. Always available, bit-exact,
    /// deterministic, the correct answer when soxr is not.
    Default,
    /// `SWR_ENGINE_SOXR`. Better passband and imaging; needs a libswresample
    /// built with `--enable-libsoxr`.
    Soxr,
};

/// Why the default engine was kept — named so tests can assert the class of
/// degradation and logs can say something actionable.
enum class SoxrFallbackReason : u8 {
    /// soxr was selected.
    None,
    /// Never attempted: `CHADVIS_USE_SOXR_ENGINE=0`, or a null context.
    NotAttempted,
    /// libswresample has no `engine` option — built without `--enable-libsoxr`.
    OptionMissing,
    /// The option exists but `av_opt_set` refused for another reason, so the
    /// diagnosis is not "rebuild FFmpeg".
    Refused,
};

/// The decision and the evidence behind it.
struct EngineChoice {
    ResamplerEngine engine{ResamplerEngine::Default};
    SoxrFallbackReason fallback{SoxrFallbackReason::None};
    /// `av_strerror` text for the failing `av_opt_set`, or empty. Never the
    /// only thing a log says — see `describe()`.
    std::string detail;

    [[nodiscard]] bool usingSoxr() const noexcept {
        return engine == ResamplerEngine::Soxr;
    }

    /// One line, always non-empty: the engine in use, or why the default was
    /// kept.
    [[nodiscard]] std::string describe() const;
};

/// Pure decision. `setEngineResult` is what `av_opt_set(ctx, "engine", "soxr",
/// 0)` returned, or `std::nullopt` when the attempt was declined. Pure so every
/// branch is assertable in a build without soxr; returns Soxr only for a 0.
[[nodiscard]] EngineChoice chooseEngine(std::optional<int> setEngineResult) noexcept;

/// `av_strerror` text for `avCode`, or empty when `avCode` is 0.
[[nodiscard]] std::string describeAvError(int avCode);

/// The impure seam: ask `ctx` for soxr before `swr_init`, log at most one line
/// per outcome per process, return the choice.
///
/// Safe on a null `ctx` (reports NotAttempted). Does not call `swr_init` —
/// options are only settable on an allocated, not-yet-initialised context.
/// Not `[[nodiscard]]`: production call sites want the fallback ignored without
/// having to `(void)` a real warning away.
EngineChoice applyEngine(SwrContext* ctx, std::string_view contextName);

/// Stable identifiers, for logs and test assertions.
[[nodiscard]] std::string_view resamplerEngineName(ResamplerEngine engine) noexcept;
[[nodiscard]] std::string_view soxrFallbackReasonName(SoxrFallbackReason reason) noexcept;

} // namespace vc
