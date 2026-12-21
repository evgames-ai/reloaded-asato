#include "RecoveredCompNetwork.hpp"
#include "../amps/RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::compressor {

void processNetworkBlock32(const float* input, float* output,
                           const NetworkWeights& weights, NetworkCondition& condition,
                           NetworkState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (unsigned frame = 0; frame < 32; ++frame) {
        // Original AVX kernel updates all 96 affine scale/offset pairs first,
        // once for every input sample, with binary32 multiply then addition.
        for (unsigned i = 0; i < 96; ++i) {
            const float ds = condition.targetScale[i] - condition.currentScale[i];
            const float db = condition.targetOffset[i] - condition.currentOffset[i];
            condition.currentScale[i] = ds * 0.001f + condition.currentScale[i];
            condition.currentOffset[i] = db * 0.001f + condition.currentOffset[i];
        }
        const float sample = input[frame];
        for (unsigned layer = 0; layer < 2; ++layer) {
            float* const hidden = state.hidden.data() + layer * 8;
            float* const linear = state.scratch.data();
            const float* const biases = weights.biases.data() + layer * 48;
            for (unsigned j = 0; j < 48; ++j) linear[j] = biases[j];
            if (layer == 0) {
                for (unsigned j = 0; j < 24; ++j)
                    linear[j] = sample * weights.inputFirst[j] + linear[j];
                for (unsigned i = 0; i < 8; ++i)
                    for (unsigned j = 0; j < 24; ++j)
                        linear[24 + j] = state.hidden[i] * weights.recurrentFirst[i * 24 + j] + linear[24 + j];
            } else {
                // Updated lower-layer state feeds the second layer. Its own
                // recurrence uses the previous second-layer hidden vector.
                for (unsigned i = 0; i < 8; ++i)
                    for (unsigned j = 0; j < 24; ++j) {
                        linear[j] = state.hidden[i] * weights.inputSecond[i * 24 + j] + linear[j];
                        linear[24 + j] = state.hidden[8 + i] * weights.recurrentSecond[i * 24 + j] + linear[24 + j];
                    }
            }
            for (unsigned j = 0; j < 48; ++j) {
                const auto index = layer * 48 + j;
                linear[j] = condition.currentScale[index] * linear[j] + condition.currentOffset[index];
            }
            for (unsigned j = 0; j < 16; ++j) {
                const float half = (linear[24 + j] + linear[j]) * 0.5f;
                linear[48 + j] = amps::networkTanh(half) * 0.5f + 0.5f;
            }
            for (unsigned j = 0; j < 8; ++j) {
                const float candidateInput = linear[40 + j] * linear[48 + j] + linear[16 + j];
                const float candidate = amps::networkTanh(candidateInput);
                const float complement = 1.0f - linear[56 + j];
                const float delta = candidate - hidden[j];
                hidden[j] = (complement * delta) * 1.0f + hidden[j];
            }
        }
        // AVX projection's vperm2f128 + two vhaddps reductions. Preserve its
        // tree rather than accumulating a scalar sum in a different order.
        float products[8];
        for (unsigned i = 0; i < 8; ++i) products[i] = state.hidden[8 + i] * weights.output[i];
        const float s0 = products[4] + products[0];
        const float s1 = products[5] + products[1];
        const float s2 = products[6] + products[2];
        const float s3 = products[7] + products[3];
        const float first = s0 + s1;
        const float second = s2 + s3;
        const float total = first + second;
        output[frame] = total + weights.outputBias;
    }
}

} // namespace reloaded::dsp::compressor
