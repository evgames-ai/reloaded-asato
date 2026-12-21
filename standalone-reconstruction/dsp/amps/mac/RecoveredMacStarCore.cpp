#include "RecoveredMacStarCore.hpp"
#include "RecoveredMacAmpNetworkCore.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstdint>
#include <cstring>

#if !defined(__aarch64__) || !defined(__APPLE__)
#error This private candidate requires Apple ARM64 NEON and libSystem tanhf.
#endif

namespace reloaded::dsp::amps::mac {

bool updateStarCondition(const StarNativeControls& controls, const StarModelData& weights, StarCoreState& state) noexcept {
    for (float x : controls)
        if (!std::isfinite(x)) return false;

    auto& scratch = state.hyperScratch;
    // [16aeca4..16af348]. The scalar nonalias-equivalent order is seven
    // FMADDs per output, controls ascending. Explicit fmaf survives contract(off).
    for (unsigned output = 0; output < 32; ++output) {
        float acc = weights.hyperBias[output];
        for (unsigned input = 0; input < 7; ++input)
            acc = std::fma(weights.hyperWeights[output * 7 + input], controls[input], acc);
        scratch[32 + output] = acc;
    }
    // [16af358..16af51c]; -fno-builtin-tanhf preserves a normal libSystem call.
    for (unsigned output = 0; output < 32; ++output)
        scratch[output] = ::tanhf(scratch[32 + output]);

    // [16af554..16af91c], two layers, each output starts at bias and sees
    // input features 0..31 in ascending sequential FMADD order.
    for (unsigned layer = 0; layer < 2; ++layer) {
        for (unsigned output = 0; output < 32; ++output) {
            float acc = weights.hyperBias[(layer + 1) * 32 + output];
            for (unsigned input = 0; input < 32; ++input)
                acc = std::fma(weights.hyperWeights[224 + layer * 1024 + output * 32 + input],
                               scratch[input], acc);
            scratch[32 + output] = acc;
        }
        for (unsigned output = 0; output < 32; ++output)
            scratch[output] = ::tanhf(scratch[32 + output]);
    }
    for (unsigned i = 0; i < 32; ++i) state.features[i] = scratch[i];
    state.condition.targetScale = weights.scaleBias;
    state.condition.targetOffset = weights.offsetBias;
    // [16afa64..16afbcc]: layer -> feature -> four adjacent gate outputs.
    for (unsigned layer = 0; layer < 3; ++layer)
        for (unsigned feature = 0; feature < 32; ++feature)
            for (unsigned output = 0; output < 96; output += 4) {
                const auto i = layer * 3072 + feature * 96 + output;
                const auto j = layer * 96 + output;
                const auto f = vdupq_n_f32(state.features[feature]);
                vst1q_f32(state.condition.targetScale.data() + j,
                    vfmaq_f32(vld1q_f32(state.condition.targetScale.data() + j), f,
                               vld1q_f32(weights.scaleMatrix.data() + i)));
                vst1q_f32(state.condition.targetOffset.data() + j,
                    vfmaq_f32(vld1q_f32(state.condition.targetOffset.data() + j), f,
                               vld1q_f32(weights.offsetMatrix.data() + i)));
            }
    return true;
}

void processStarCoreBlock32(const float* input, float* output, const StarModelData& weights, StarCoreState& state) noexcept {
    processMacAmpNetworkBlock32(input, output, weights.network, state.condition, state.recurrent);
}
} // namespace reloaded::dsp::amps::mac
