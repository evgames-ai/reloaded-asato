#include "RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::amps {

float networkTanh(float input) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float x = input < -8.0f ? -8.0f : input > 8.0f ? 8.0f : input;
    const float square = x * x;
    float numerator = 0x1.c2df5ap-19f * square;
    numerator = numerator + 0x1.1986a6p-9f;
    numerator = square * numerator;
    numerator = numerator + 0x1.f1c54cp-4f;
    numerator = square * numerator;
    numerator = numerator + 0x1.fffe70p-1f;
    numerator = numerator * x;
    float denominator = 0x1.0df786p-13f * square;
    denominator = denominator + 0x1.4f2c38p-6f;
    denominator = square * denominator;
    denominator = denominator + 0x1.d1bcb8p-2f;
    denominator = square * denominator;
    denominator = denominator + 1.0f;
    return numerator / denominator;
}

void processNetworkBlock32(const float* input, float* output,
                           const NetworkWeights& weights,
                           NetworkCondition& condition, NetworkState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto& scratch = state.scratch;
    auto& hidden = state.hidden;
    for (unsigned frame = 0; frame < 32; ++frame) {
        for (unsigned index = 0; index < 288; ++index) {
            const float scaleDelta = condition.targetScale[index] - condition.currentScale[index];
            const float scaleStep = scaleDelta * 0.001f;
            condition.currentScale[index] = scaleStep + condition.currentScale[index];
            const float offsetDelta = condition.targetOffset[index] - condition.currentOffset[index];
            const float offsetStep = offsetDelta * 0.001f;
            condition.currentOffset[index] = condition.currentOffset[index] + offsetStep;
        }
        const float sample = input[frame];
        for (unsigned layer = 0; layer < 3; ++layer) {
            const unsigned biasBase = layer * 96u;
            for (unsigned index = 0; index < 96; ++index)
                scratch[index] = weights.biases[biasBase + index];
            if (layer == 0) {
                for (unsigned gate = 0; gate < 48; ++gate) {
                    const float product = sample * weights.input[gate];
                    scratch[gate] = product + scratch[gate];
                }
            }
            // Preserve accumulation order by input neuron, with every multiply
            // and add rounded separately as in VMULPS + VADDPS (no FMA).
            for (unsigned neuron = 0; neuron < 16; ++neuron) {
                const float recurrentInput = hidden[layer * 16u + neuron];
                const auto recurrentBase = layer == 0 ? neuron * 48u
                    : (layer - 1u) * 768u + neuron * 48u;
                for (unsigned gate = 0; gate < 48; ++gate) {
                    if (layer != 0) {
                        const float incoming = hidden[(layer - 1u) * 16u + neuron];
                        const float product = incoming * weights.inputUpper[recurrentBase + gate];
                        scratch[gate] = product + scratch[gate];
                    }
                    const float weight = layer == 0 ? weights.recurrentFirst[recurrentBase + gate]
                        : weights.recurrentUpper[recurrentBase + gate];
                    const float product = recurrentInput * weight;
                    scratch[48u + gate] = product + scratch[48u + gate];
                }
            }
            for (unsigned gate = 0; gate < 96; ++gate) {
                const float product = condition.currentScale[biasBase + gate] * scratch[gate];
                scratch[gate] = product + condition.currentOffset[biasBase + gate];
            }
            for (unsigned gate = 0; gate < 32; ++gate) {
                const float sum = scratch[48u + gate] + scratch[gate];
                const float half = sum * 0.5f;
                const float shaped = networkTanh(half);
                const float scaled = shaped * 0.5f;
                scratch[96u + gate] = scaled + 0.5f;
            }
            for (unsigned neuron = 0; neuron < 16; ++neuron) {
                const float resetProduct = scratch[80u + neuron] * scratch[96u + neuron];
                const float candidateInput = resetProduct + scratch[32u + neuron];
                const float candidate = networkTanh(candidateInput);
                const float inverseUpdate = 1.0f - scratch[112u + neuron];
                const unsigned index = layer * 16u + neuron;
                const float delta = candidate - hidden[index];
                const float product = inverseUpdate * delta;
                const float rateProduct = product * 1.0f;
                hidden[index] = rateProduct + hidden[index];
            }
        }
        float result = weights.outputBias;
        for (unsigned group = 0; group < 2; ++group) {
            float product[8];
            for (unsigned index = 0; index < 8; ++index)
                product[index] = hidden[32u + group * 8u + index] * weights.output[group * 8u + index];
            const float a = product[4] + product[0];
            const float b = product[5] + product[1];
            const float c = product[6] + product[2];
            const float d = product[7] + product[3];
            const float first = a + b;
            const float second = c + d;
            const float sum = first + second;
            result = result + sum;
        }
        output[frame] = result;
    }
}

} // namespace reloaded::dsp::amps
