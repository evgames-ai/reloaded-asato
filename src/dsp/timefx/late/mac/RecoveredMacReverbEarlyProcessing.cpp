#include "RecoveredMacReverbPredelayProcessing.hpp"
#include "RecoveredMacReverbEarlyProcessing.hpp"
#include "RecoveredMacReverbEarlyArithmetic.hpp"
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::timefx::late::mac {
namespace {
// Existing OWN split-copy policy, including its inclusive end sentinel.
// This does not qualify the native copy or predelay callees.
void ringWrite(std::array<float, earlyRingSize>& ring, std::uint32_t& index,
               const float* input) noexcept {
    const auto first = std::min<std::size_t>(earlyBlockSize, earlyRingSize - index);
    const auto rest = earlyBlockSize - first;
    std::memcpy(ring.data() + index, input, first * sizeof(float));
    std::memcpy(ring.data(), input + first, rest * sizeof(float));
    index = static_cast<std::uint32_t>(rest == 0 ? index + earlyBlockSize : rest);
}

void ringRead(const std::array<float, earlyRingSize>& ring, std::uint32_t& index,
              float* output) noexcept {
    const auto first = std::min<std::size_t>(earlyBlockSize, earlyRingSize - index);
    const auto rest = earlyBlockSize - first;
    std::memcpy(output, ring.data() + index, first * sizeof(float));
    std::memcpy(output + first, ring.data(), rest * sizeof(float));
    index = static_cast<std::uint32_t>(rest == 0 ? index + earlyBlockSize : rest);
}

void stereoTap16Block32(float* left, float* right, const float* mono,
                               StereoTap16& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    ringWrite(state.ringLeft, state.writeLeft, mono);
    ringWrite(state.ringRight, state.writeRight, mono);
    std::fill_n(left, earlyBlockSize, 0.0f);
    std::fill_n(right, earlyBlockSize, 0.0f);
    std::array<float, earlyBlockSize> tapLeft, tapRight;
    for (std::size_t tap = 0; tap < earlyTapCount; ++tap) {
        ringRead(state.ringLeft, state.readLeft[tap], tapLeft.data());
        ringRead(state.ringRight, state.readRight[tap], tapRight.data());
        arithmetic::accumulateEarlyTapBlock32(left,right,tapLeft.data(),tapRight.data(),
                                              state.gainLeft[tap],state.gainRight[tap]);
    }
}

} // namespace

void processMacReverbEarlyBlock32(float* left, float* right,
                                    EarlyReflectionsState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (std::size_t i = 0; i < earlyBlockSize; ++i)
        state.monoScratch[i] = ((left[i] + right[i]) * 0.5f) * 0.25f;
    processMacReverbPredelayBlock32(state.monoScratch.data(), state.predelay);
    stereoTap16Block32(state.leftScratch.data(), state.rightScratch.data(),
                              state.monoScratch.data(), state.taps);
    std::copy(state.leftScratch.begin(), state.leftScratch.end(), left);
    std::copy(state.rightScratch.begin(), state.rightScratch.end(), right);
}


} // namespace reloaded::dsp::timefx::late::mac
