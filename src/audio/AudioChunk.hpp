#pragma once
// AudioChunk.hpp - lightweight non-owning view over interleaved PCM, threaded through
// AudioQueue producers and consumers. Owns no sample storage and never enters lock-free
// queue internals (the queues still store AudioFrame values).

#include <span>
#include "util/Types.hpp"

namespace vc {

/**
 * @brief Non-owning view of interleaved float PCM samples.
 *
 * Passed by value; samples must outlive the chunk (callers pass engine-owned
 * buffers such as AudioEngine::scratchBuffer_).
 */
struct AudioChunk {
    std::span<const f32> samples;
    u32 channels{2};
    u32 sampleRate{48000};

    [[nodiscard]] u32 frameCount() const {
        return channels > 0 ? static_cast<u32>(samples.size()) / channels : 0;
    }
};

} // namespace vc
