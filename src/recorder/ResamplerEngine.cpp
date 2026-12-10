/**
 * @file ResamplerEngine.cpp
 * The soxr engine choice, and the honest reason it is refused.
 *
 * Measurements are in the header. Short version: the entry point is
 * `av_opt_set(ctx, "engine", "soxr", 0)`, not the nonexistent `swr_set_engine`,
 * and AVERROR_OPTION_NOT_FOUND is a *normal* outcome on a correctly built FFmpeg.
 */

#include "recorder/ResamplerEngine.hpp"

extern "C" {
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <array>
#include <mutex>

#include "core/Logger.hpp"

namespace vc {

namespace {

// At most two log lines per process: a context is built per file and per
// recording, so an unconditional log turns a routine fact into noise that scrolls a
// real diagnostic away. These flags keep applyEngine's "logged once" promise.
std::once_flag g_loggedSoxrSelected;
std::once_flag g_loggedFallback;

// `CHADVIS_USE_SOXR_ENGINE` defaults to ON, deliberately against what the
// configure-time probe implies: the probe only sees whether libsoxr is installed on
// the machine, which says nothing about --enable-libsoxr in this libswresample. So
// the flag means "asked not to try", never "certain it works"; the runtime probe
// stays the only authority.
#if defined(CHADVIS_USE_SOXR_ENGINE) && !CHADVIS_USE_SOXR_ENGINE
constexpr bool kEngineAttemptAllowed = false;
#else
constexpr bool kEngineAttemptAllowed = true;
#endif

} // namespace

std::string_view resamplerEngineName(ResamplerEngine engine) noexcept {
    switch (engine) {
    case ResamplerEngine::Default:
        return "swr (libswresample)";
    case ResamplerEngine::Soxr:
        return "soxr";
    }
    return "unknown";
}

std::string_view soxrFallbackReasonName(SoxrFallbackReason reason) noexcept {
    switch (reason) {
    case SoxrFallbackReason::None:
        return "soxr selected";
    case SoxrFallbackReason::NotAttempted:
        return "soxr not attempted (CHADVIS_USE_SOXR_ENGINE=0)";
    case SoxrFallbackReason::OptionMissing:
        return "this libswresample was built without --enable-libsoxr";
    case SoxrFallbackReason::Refused:
        return "libswresample refused the soxr engine";
    }
    return "unknown";
}

std::string describeAvError(int avCode) {
    if (avCode == 0) return {};
    std::array<char, 128> buf{};
    // av_strerror writes at most buflen-1 bytes and NUL-terminates. A failure to
    // build the message is itself not worth propagating: the numeric code is
    // already in the choice and `soxrFallbackReasonName` carries the diagnosis.
    if (av_strerror(avCode, buf.data(), static_cast<std::size_t>(buf.size())) < 0)
        return "AVERROR(" + std::to_string(avCode) + ")";
    return {buf.data()};
}

EngineChoice chooseEngine(std::optional<int> setEngineResult) noexcept {
    EngineChoice choice{};
    if (!setEngineResult.has_value()) {
        choice.fallback = SoxrFallbackReason::NotAttempted;
        return choice;
    }
    if (*setEngineResult == 0) {
        choice.engine = ResamplerEngine::Soxr;
        choice.fallback = SoxrFallbackReason::None;
        return choice;
    }

    choice.detail = describeAvError(*setEngineResult);
    // Measured on a correctly configured FFmpeg without --enable-libsoxr:
    // AVERROR_OPTION_NOT_FOUND (-1414549496), av_strerror "Option not found", because
    // libswresample omits the option rather than refusing at init. Only this case is
    // fixed by rebuilding FFmpeg, so it must not be reported as a generic refusal.
    choice.fallback = (*setEngineResult == AVERROR_OPTION_NOT_FOUND)
                              ? SoxrFallbackReason::OptionMissing
                              : SoxrFallbackReason::Refused;
    return choice;
}

std::string EngineChoice::describe() const {
    if (usingSoxr())
        return "soxr";
    std::string out = "libswresample's own resampler -- ";
    out += soxrFallbackReasonName(fallback);
    if (!detail.empty()) {
        out += " (";
        out += detail;
        out += ")";
    }
    return out;
}

EngineChoice applyEngine(SwrContext* ctx, std::string_view contextName) {
    if (!ctx || !kEngineAttemptAllowed)
        return chooseEngine(std::nullopt);

    const EngineChoice choice = chooseEngine(av_opt_set(ctx, "engine", "soxr", 0));

    // INFO, not WARN: this is the expected outcome without soxr, changes no output,
    // and a WARN on every startup trains people to ignore warnings. The message still
    // names the reason, so "why is quality lower than expected" is in the log.
    if (choice.usingSoxr()) {
        std::call_once(g_loggedSoxrSelected, [&] {
            LOG_INFO("{} resampler: {}", contextName, choice.describe());
        });
    } else {
        std::call_once(g_loggedFallback, [&] {
            LOG_INFO("{} resampler: {}", contextName, choice.describe());
        });
    }
    return choice;
}

} // namespace vc
