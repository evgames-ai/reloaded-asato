#include "RecoveredMacReverbPredelayProcessing.hpp"
#include "../../../amps/mac/RecoveredMacMonoGain.hpp"
#include "../../../RecoveredGain.hpp"
#include <array>
#include <cmath>

namespace reloaded::dsp::timefx::late::mac {
namespace {
void applyMacGain(float* samples,Smoother20& smoother) noexcept {
    GainState gain { smoother.current, smoother.target, smoother.remainingSamples };
    ::reloaded::dsp::amps::mac::processMonoGainBlock32(samples,gain);
    smoother.current = gain.current;
    smoother.remainingSamples = gain.remainingSamples;
}

void setTarget(Smoother20& smoother, float target) noexcept {
    GainState gain { smoother.current, smoother.target, smoother.remainingSamples };
    const GainTiming timing { smoother.sampleRate, smoother.smoothingMilliseconds };
    setGainTarget(gain, timing, target);
    smoother.current = gain.current;
    smoother.target = gain.target;
    smoother.remainingSamples = gain.remainingSamples;
}
} // namespace

void processMacReverbPredelayBlock32(float* samples, CrossfadePredelay& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float, earlyBlockSize> head0, head1;
    for (std::size_t i = 0; i < earlyBlockSize; ++i) {
        head0[i] = state.ring[(state.writeIndex - state.delay[0] + i) & 0x3fff];
        head1[i] = state.ring[(state.writeIndex - state.delay[1] + i) & 0x3fff];
    }
    applyMacGain(head0.data(), state.gains[0]);
    applyMacGain(head1.data(), state.gains[1]);
    if (state.pending != 0) {
        constexpr float epsilon = 0x1.4f8b58p-17f;
        const auto& selected = state.gains[state.activeHead];
        if (!(std::fabs(selected.target - selected.current) > epsilon
              && !(selected.remainingSamples <= 0.0f))) {
            state.activeHead = 1u - state.activeHead;
            setTarget(state.gains[state.activeHead], 1.0f);
            state.pending = 0;
        }
    }
    for (std::size_t i = 0; i < earlyBlockSize; ++i) {
        state.ring[state.writeIndex] = samples[i];
        state.writeIndex = (state.writeIndex + 1) & 0x3fff;
        samples[i] = head1[i] + head0[i];
    }
}
} // namespace reloaded::dsp::timefx::late::mac
