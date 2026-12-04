#pragma once
/**
 * @file OffscreenRenderSpike.hpp
 * Measures, on the machine that runs it, whether a GL context can render pixels on
 * a background thread.
 *
 * Why it exists: projectM v4 draws into framebuffer 0 (it binds
 * GL_DRAW_FRAMEBUFFER to 0 before its closing texture copy), VisualizerRenderer
 * takes `isExposed` as a parameter but still needs a drawable, and it inherits
 * QOpenGLFunctions_3_3_Core, whose initializeOpenGLFunctions() returns false
 * without a current context — so a raw CGL context is not enough. RenderQueue's
 * default of 2 assumed two GL contexts could run at once and nobody had checked.
 *
 * Answer, measured on macOS 2026-10-04: **NeedsMainThread, and
 * RenderQueue::setMaxConcurrent(1)**. A context does create and become current on a
 * worker and projectM does initialise and render there — but the drawable has no
 * colour buffer, glReadPixels returns GL_INVALID_FRAMEBUFFER_OPERATION and 0
 * non-zero bytes. Every frame must be marshalled onto the GUI thread, so N
 * concurrent jobs are N interleaved jobs over one context, not N running jobs. The
 * 2 was argued from an 8.3 MB per-frame readback; the binding constraint is
 * GL/drawable affinity, and the throughput argument moves to several encoders fed
 * by one interleaved context.
 *
 * Two measured numbers that shape the fix rather than the verdict: there is no
 * per-job context leak (120 create/destroy cycles: +10 KiB/cycle, 1.18 MiB spread,
 * versus +175 KiB/cycle once a pm::Engine is booted per cycle), and two live
 * contexts cost ~1% more per frame than one (31.7 vs 31.4 ms, alternating on the
 * GUI thread). Hence one long-lived context and one long-lived pm::Engine, each job
 * with its own encoder.
 *
 * The six routes, measured out of band on macOS 14.8.8 / Qt 6.11.1 / cocoa, one
 * process each because three terminate the process. None runs in this file or its
 * test — a probe that took the ctest entry down would be worse than none — so only
 * the two non-fatal ones run live:
 *
 *  1. QOffscreenSurface + QOpenGLContext on a worker: creates, becomes current,
 *     projectM initialises and renders, but framebuffer 0 is
 *     GL_FRAMEBUFFER_UNDEFINED (0x8219) with GL_VIEWPORT 0x0, glClear/glReadPixels
 *     return GL_INVALID_FRAMEBUFFER_OPERATION, readback all zero. The only
 *     off-thread route that does not die, and the one run live.
 *  2. The same pair on the main thread: exactly the same incomplete framebuffer.
 *     That control is what makes the verdict mean anything — the missing colour
 *     buffer is cocoa, not thread affinity, since CGLSetCurrentContext on a worker
 *     returns kCGLNoError and a working GL 4.1 context (route 3).
 *  3. Raw CGL on a worker: pixel format and context create, becomes current, reports
 *     GL_VERSION=4.1 INTEL-22.5.15 / GLSL=4.10 — still no colour buffer, and the
 *     remedy is gone: CGLCreatePBuffer returns 10005 (deprecated 10.3, removed 10.7).
 *  4. QWindow::create()/show() on a worker: AppKit raises
 *     NSInternalInconsistencyException "NSWindow should only be instantiated on the
 *     main thread!" — an Obj-C exception across Qt frames, so `libc++abi:
 *     terminating`, exit 134, not catchable.
 *  5. QOpenGLContext::makeCurrent(QWindow*) from a worker with a GUI-thread window:
 *     Qt refuses in its own code — "Cannot make QOpenGLContext current in a different
 *     thread", exit 134. It looks bypassable, which is what invites route 6.
 *  6. Raw NSOpenGLContext + setView: on a worker: SIGILL (exit 132, ud2) inside
 *     -[NSOpenGLContext setView:] for a main-thread NSWindow's view. Bypassing Qt's
 *     guard buys a crash, not a drawable.
 *
 * So macOS has no off-main-thread drawable mechanism left at all — a platform
 * property, not something this repository can restructure away.
 *
 * `runOffscreenRenderProbe` must run on the QGuiApplication's thread; it creates and
 * joins its own workers, logs nothing and records everything in the report.
 */

#include "util/Types.hpp"

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

namespace vc {

/// What a render worker should do about background-thread rendering.
enum class RenderThreadVerdict {
    /// A real, full-sized drawable exists off the main thread. Workers may render.
    Supported,
    /// The context works off the main thread, the drawable does not: all GL work
    /// is marshalled onto the GUI thread, so N jobs interleave over one context.
    NeedsMainThread,
    /// No usable GL context at all. Rendering is impossible here and the product
    /// must show a visible error rather than write a black file.
    Unsupported,
};

[[nodiscard]] const char* toString(RenderThreadVerdict verdict) noexcept;

/// The concurrency ceiling this verdict permits, as a value for
/// `RenderQueue::setMaxConcurrent`.
///
/// - `Supported` -> **-1**: no ceiling follows from the verdict; the frame-cost pass
///   decides. A number here would put the invented `kDefaultMaxConcurrent` guess
///   back.
/// - `NeedsMainThread` -> **1**: every frame is marshalled onto the GUI thread, and
///   two contexts on two threads is impossible here, not merely slower (measured:
///   makeCurrent refuses a foreign thread, -[NSOpenGLContext setView:] traps).
/// - `Unsupported` -> **0**: do not render, and say so instead of writing black.
[[nodiscard]] int offscreenVerdictMaxConcurrency(RenderThreadVerdict verdict) noexcept;

/// Human-readable name for a `glGetError()` value, so a report says
/// `GL_INVALID_FRAMEBUFFER_OPERATION` instead of `0x506`. Never null; unknown values come
/// back as `GL_UNKNOWN_ERROR(0x…)`.
[[nodiscard]] const char* toString(u32 glError) noexcept;

/// Human-readable name for a `glCheckFramebufferStatus` value; unknown values come
/// back as `GL_FRAMEBUFFER_UNKNOWN(0x…)`. Reported instead of GL_RED_BITS /
/// GL_DEPTH_BITS, which are not valid on a core-profile context on the macOS driver
/// (measured GL_INVALID_ENUM on a window-backed context that demonstrably holds
/// pixels), so they reported a broken and a working drawable identically.
[[nodiscard]] const char* toStringFramebufferStatus(u32 status) noexcept;

/// One measured frame, with the numbers rather than adjectives: a solid black or
/// a failed readback is what a `frame != nullptr` check would happily accept.
struct FrameProbe {
    u32 width{0};
    u32 height{0};
    usize bytes{0};
    u64 nonZeroBytes{0};
    double nonZeroFraction{0.0};
    u64 checksum{0}; ///< FNV-1a over the raw RGBA bytes; 0 for an all-zero buffer.
    /// glCheckFramebufferStatus of the default framebuffer — projectM's only
    /// destination.
    u32 framebufferStatus{0};
    /// `GL_VIEWPORT` after the same bind. 0x0 separates "no colour buffer" from "a
    /// small one".
    u32 viewportWidth{0};
    u32 viewportHeight{0};
    u32 glError{0};
    u32 framesRendered{0};
    /// Every channel matched a sentinel colour written by a preceding glClear. A
    /// failed read can leave the destination buffer non-zero, and those bytes are
    /// not a picture.
    bool sentinelHeld{false};
    u32 sentinelClearError{0};
    u32 sentinelReadError{0};

    [[nodiscard]] bool usable() const noexcept {
        return width != 0 && height != 0 && nonZeroBytes > 0 && glError == 0 && sentinelHeld;
    }
};

struct OffscreenProbeConfig {
    /// Encode resolution: both drawable and per-frame readback size (1920x1080x4 =
    /// 8.3 MB), the number the old `kDefaultMaxConcurrent = 2` was argued from.
    u32 width{1920};
    u32 height{1080};
    u32 sampleRate{48000};
    u32 fps{60};

    /// Frames rendered before the timed ones, so preset load and shader compile do
    /// not land in the mean.
    u32 warmupFrames{8};
    /// Timed frames for the single-context and dual-context means.
    u32 measureFrames{30};

    /// create/destroy cycles for the leak measurement — the step people skip, and
    /// the one that bites in production.
    u32 teardownCycles{24};

    /// What a teardown cycle owns and destroys. Separable so the leak can be
    /// attributed: with `teardownInitializeProjectm` off, growth belongs to the
    /// context/driver rather than projectM — opposite fixes (one long-lived engine
    /// vs one long-lived context).
    bool teardownInitializeProjectm{true};
    bool teardownReadback{true};

    bool measureOffThread{true};
    bool measureMainThreadControl{true};
    bool measureFrameCost{true};
    bool measureTeardown{true};
    /// Two contexts alive at once, alternating frames. Only meaningful when
    /// `measureFrameCost` is also on.
    bool measureDualContext{true};
};

struct OffscreenProbeReport {
    RenderThreadVerdict verdict{RenderThreadVerdict::Unsupported};
    /// Explanation of the verdict. For logs, never for a branch.
    std::string reason;
    /// QPA plugin name, because the answer is a property of the plugin, not of the
    /// OS name.
    std::string platform;

    // --- background thread ---
    bool offThreadContextCreated{false};
    bool offThreadContextCurrent{false};
    /// Recorded separately from `offThreadFrame.usable()`: "projectM ran" and
    /// "pixels came out" are different claims.
    bool offThreadProjectmInitialized{false};
    bool offThreadProjectmRendered{false};
    FrameProbe offThreadFrame{};
    std::string offThreadFailure;

    // --- main-thread control ---
    bool mainThreadDrawableAvailable{false};
    bool mainThreadProjectmInitialized{false};
    FrameProbe mainThreadFrame{};
    std::string mainThreadFailure;

    // --- offscreen-surface control, on the GUI thread ---
    // The same QOffscreenSurface + QOpenGLContext on a thread that definitely has a
    // drawable: this is what turns "the worker had no colour buffer" into "the
    // platform gives none on an offscreen surface, on any thread".
    bool offscreenSurfaceOnMainThreadAttempted{false};
    bool offscreenSurfaceOnMainThreadValid{false};
    FrameProbe offscreenSurfaceOnMainThreadFrame{};
    std::string offscreenSurfaceOnMainThreadFailure;

    /// The two controls disagree: window-backed complete, offscreen-surface not. When
    /// false the reason must not blame thread affinity — the surface was the variable.
    bool drawableShapeIsTheVariable{false};

    // --- teardown ---
    u32 teardownCycles{0};
    u32 teardownRenderedCycles{0};
    /// Resident bytes after each cycle, first entry pre-loop. Only the slope separates
    /// a one-off driver allocation from a per-job leak.
    std::vector<usize> teardownRssBytes;
    usize rssBeforeBytes{0};
    usize rssAfterBytes{0};
    usize peakRssBytes{0};
    /// Resident bytes kept after the cycles: a per-job context leak shows here, a
    /// driver one-off does not, which is why `peak` is reported too.
    i64 rssDeltaBytes{0};
    double teardownCycleMs{0.0};
    bool rssAvailable{false};

    // --- frame cost ---
    // min/max with mean and p95: a percentile of a few samples is unreadable without
    // the range.
    u32 measuredFrames{0};
    double meanFrameMs{0.0};
    double p95FrameMs{0.0};
    double minFrameMs{0.0};
    double maxFrameMs{0.0};
    u32 dualMeasuredFrames{0};
    bool dualContextMeasured{false};
    double dualMeanFrameMs{0.0};
    double dualP95FrameMs{0.0};
    double dualMinFrameMs{0.0};
    double dualMaxFrameMs{0.0};
    /// Why the dual-context pass produced nothing. An unmeasured pass with no reason
    /// reads as a pass.
    std::string dualFailure;
};

/// Runs the probe, or explains why it could not (no QGuiApplication, wrong thread,
/// or a QPA plugin without GL). Never throws and never terminates: the fatal cocoa
/// paths above are not executed.
[[nodiscard]] std::expected<OffscreenProbeReport, std::string>
runOffscreenRenderProbe(const OffscreenProbeConfig& config = {});

/// Resident set size in bytes, or 0 when the platform cannot report it.
[[nodiscard]] usize residentSetBytes() noexcept;

/// One-line-per-measurement summary, for `std::println` in a test or a bug report.
[[nodiscard]] std::string describeOffscreenProbe(const OffscreenProbeReport& report);

/// Lines of `describeOffscreenProbe`, for `std::println` with a range.
[[nodiscard]] std::vector<std::string> offscreenProbeLines(const OffscreenProbeReport& report);

} // namespace vc