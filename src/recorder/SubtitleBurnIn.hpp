/**
 * @file SubtitleBurnIn.hpp
 * Optional post-pass: burn a subtitle track into a finished recording.
 *
 * A post-pass over a finished file, not part of recording — that is the point:
 * restyling or re-rendering a 2-second segment costs 2 seconds, not 3 minutes.
 * Nothing here touches the encode path.
 *
 * libavfilter is optional (`CHADVIS_HAS_AVFILTER`), deliberately outside
 * `CHADVIS_FFMPEG_COMPONENTS`, which FATAL_ERRORs on a missing component: if it
 * were mandatory, every stripped distro and FFmpeg-4-era container would fail to
 * build the whole app, Suno client included. Present, this file compiles and links
 * it; absent, it is not in the build and `burnInAvailable()` names the option.
 *
 * A second, runtime gate: libavfilter built without libass has no `ass` filter at
 * all — the case a minimal distro build hits most often. `burnInAvailable()` asks
 * `avfilter_get_by_name`, so such a build reports itself unsupported instead of
 * failing at the first graph.
 *
 * libass is the filter's dependency, never looked for separately: measured,
 * libavfilter links libass, libfreetype and libfontconfig while libavcodec links
 * none of them.
 *
 * Every entry point returns a `Result` (missing filter, missing font, bad path,
 * full disk are conditions, not crashes), and its writes use the recorder's
 * `WriteOutcome` rules, so a truncated burn is never reported as success.
 */

#pragma once

#include <cstdint>
#include <string>

#include "util/Result.hpp"
#include "util/Types.hpp"

namespace vc {

/// What to burn, and where.
struct BurnInOptions {
    /// The finished recording. Read only -- this pass never rewrites it.
    fs::path inputVideo;
    /// An ASS document. Empty is an error: a burn-in with no subtitles is a no-op
    /// indistinguishable from a successful render.
    fs::path subtitleFile;
    /// Where to write. The container and codec pairings come from the extension
    /// and from `videoCodec` below, the same way recording does.
    fs::path outputVideo;

    /// libavcodec encoder name. Empty means "copy the input codec's name", which
    /// is usually right for a visual edit: same codec, same settings.
    std::string videoCodec;
    /// CRF, forwarded to the encoder. Only meaningful for the x264/x265 family.
    int crf{18};

    /// Extra font directory, mapped to the filter's `fontsdir`. Empty means system
    /// fonts only.
    ///
    /// No font-name or font-size option on purpose: the `ass` filter has neither —
    /// the face and size live in the script's [V4+ Styles] row, which is why the
    /// workflow is "edit the document, re-run" rather than "pass a font".
    fs::path fontsDir;

    /// The filter's `original_size`: what libass scales PlayRes against. (0,0) reads
    /// it from the input.
    u32 sourceWidth{0};
    u32 sourceHeight{0};
};

/// Can this build burn in at all? False without libavfilter, or with a library
/// that carries no `ass` filter.
bool burnInAvailable();

/// Why `burnInAvailable()` said no; empty when it said yes. Surface it verbatim:
/// "no burn-in in this build" and "no `ass` filter in this libavfilter" are
/// different problems.
std::string burnInUnavailableReason();

/// Burn `subtitleFile` into `inputVideo`, writing `outputVideo`.
///
/// Pure: (input, document, options) -> output file, re-runnable — change a style,
/// run it again over a short segment. The input is opened read-only.
///
/// A refused packet makes this return an error, through the same `WriteOutcome`
/// classification the recorder uses, so a broken file is never called a success.
Result<void> burnInSubtitles(const BurnInOptions& options);

} // namespace vc
