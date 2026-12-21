#include "RecoveredD30.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
#include "D30ModelData.inc"
constexpr float tanhTable[256] {
#include "ConditionerTanhTable.inc"
};
std::uint32_t bits(float value) noexcept {
    std::uint32_t result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}
float fromBits(std::uint32_t value) noexcept {
    float result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}
}

const D30ModelData& d30ModelData() noexcept { return modelData; }

float conditionerTanh(float value) noexcept {
    const auto word = bits(value), sign = word & 0x80000000u;
    const auto absolute = fromBits(word & 0x7fffffffu);
    if (absolute >= 10.0f) return fromBits(sign | 0x3f800000u);
    const float rounded = absolute + 524288.0f;
    const auto index = bits(rounded) & 0xffu;
    const float residual = absolute - (rounded - 524288.0f);
    const float squared = residual * residual;
    const float p = fromBits(0x3f0002abu) * squared + 1.0f;
    const float q = (fromBits(0x3e2aa889u) * squared + 1.0f) * residual;
    const float numerator = p * tanhTable[index] + q;
    const float denominator = q * tanhTable[index] + p;
    return fromBits(bits(numerator / denominator) | sign);
}

void updateD30Condition(const std::array<float, 4>& controls,
                        const D30ModelData& model, D30State& state) noexcept {
    auto& scratch = state.hyperScratch;
    for (unsigned neuron = 0; neuron < 16; ++neuron) {
        float result = model.hyperBias[neuron];
        for (unsigned input = 0; input < 4; ++input)
            result += model.hyperWeights[neuron * 4 + input] * controls[input];
        scratch[16 + neuron] = result;
    }
    for (unsigned neuron = 0; neuron < 16; ++neuron)
        scratch[neuron] = conditionerTanh(scratch[16 + neuron]);
    for (unsigned layer = 0; layer < 2; ++layer) {
        for (unsigned neuron = 0; neuron < 16; ++neuron) {
            float result = model.hyperBias[(layer + 1) * 16 + neuron];
            for (unsigned input = 0; input < 16; ++input)
                result += model.hyperWeights[64 + layer * 256 + neuron * 16 + input] * scratch[input];
            scratch[16 + neuron] = result;
        }
        for (unsigned neuron = 0; neuron < 16; ++neuron)
            scratch[neuron] = conditionerTanh(scratch[16 + neuron]);
    }
    for (unsigned neuron = 0; neuron < 16; ++neuron)
        state.features[neuron] = scratch[neuron];
    state.condition.targetScale = model.scaleBias;
    state.condition.targetOffset = model.offsetBias;
    for (unsigned layer = 0; layer < 3; ++layer) {
        for (unsigned feature = 0; feature < 16; ++feature) {
            for (unsigned output = 0; output < 96; ++output) {
                const auto matrixIndex = layer * 1536 + feature * 96 + output;
                const auto targetIndex = layer * 96 + output;
                state.condition.targetScale[targetIndex] += state.features[feature] * model.scaleMatrix[matrixIndex];
                state.condition.targetOffset[targetIndex] += state.features[feature] * model.offsetMatrix[matrixIndex];
            }
        }
    }
}

void prepareD30(const std::array<float, 4>& controls, D30State& state) noexcept {
    state = D30State {};
    state.recurrent.hidden = modelData.initialHidden;
    updateD30Condition(controls, modelData, state);
}

void processD30NeuralBlock32(const float* input, float* output, D30State& state) noexcept {
    processNetworkBlock32(input, output, modelData.network, state.condition, state.recurrent);
}
} // namespace reloaded::dsp::amps
