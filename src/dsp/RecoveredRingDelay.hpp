#pragma once

#include <array>
#include <cstdint>

namespace reloaded::dsp {

// Semantic state of the 128-cell copy/delay kernel at Windows VA 0x140581b20.
// This is not an implementation of the product's tape delay effect.
struct RingDelay128State {
    std::array<float, 128> samples {};
    std::uint32_t writeIndex = 0;
    std::uint32_t delaySamples = 0;
};

// Processes exactly 32 floats in place. writeIndex must be < 128 on entry.
// Delay is reduced modulo 128 by the original read-index arithmetic.
void processRingDelayBlock32(float* samples, RingDelay128State& state) noexcept;

} // namespace reloaded::dsp
