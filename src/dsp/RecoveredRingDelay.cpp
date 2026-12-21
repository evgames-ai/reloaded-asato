#include "RecoveredRingDelay.hpp"

#include <cstring>

namespace reloaded::dsp {

void processRingDelayBlock32(float* samples, RingDelay128State& state) noexcept {
    for (unsigned i = 0; i < 32; ++i) {
        // MOV copies preserve raw payloads (including NaN payloads). Write
        // precedes read, which is observable when delaySamples % 128 == 0.
        std::memcpy(&state.samples[state.writeIndex], &samples[i], sizeof(float));
        const auto readIndex = (state.writeIndex - state.delaySamples) & 127u;
        std::memcpy(&samples[i], &state.samples[readIndex], sizeof(float));
        state.writeIndex = (state.writeIndex + 1u) & 127u;
    }
}

} // namespace reloaded::dsp
