#pragma once
// RenderVerdict.hpp -- the batch renderer's threading verdict and its name.
//
// The minimal slice of OffscreenRenderSpike production needs; the live GL probe is
// test-only now. The measured answer lives here in prose, not in shipped code.

#include "util/Types.hpp"

#include <cstdint>

namespace vc {

/// What a render worker should do about background-thread rendering.
enum class RenderThreadVerdict {
    Supported,
    NeedsMainThread,
    Unsupported,
};

[[nodiscard]] const char* toString(RenderThreadVerdict verdict) noexcept;

/// Concurrency ceiling a verdict permits for RenderQueue::setMaxConcurrent.
/// -1: no ceiling (frame-cost decides). 1: marshal onto the GUI thread.
[[nodiscard]] int offscreenVerdictMaxConcurrency(RenderThreadVerdict verdict) noexcept;

} // namespace vc
