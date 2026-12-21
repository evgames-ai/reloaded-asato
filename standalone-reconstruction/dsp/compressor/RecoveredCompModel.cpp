#include "RecoveredCompModel.hpp"
#include "../amps/RecoveredD30.hpp"

namespace reloaded::dsp::compressor {
namespace {
#include "CompModelData.inc"
}

const CompModelData& compModelData() noexcept { return modelData; }

void updateCompCondition(float compression, const CompModelData& model, CompState& state) noexcept {
    auto& scratch = state.hyperScratch;
    for (unsigned neuron = 0; neuron < 16; ++neuron)
        scratch[16 + neuron] = model.hyperWeights[neuron] * compression + model.hyperBias[neuron];
    for (unsigned neuron = 0; neuron < 16; ++neuron)
        scratch[neuron] = amps::conditionerTanh(scratch[16 + neuron]);
    for (unsigned layer = 0; layer < 2; ++layer) {
        for (unsigned neuron = 0; neuron < 16; ++neuron) {
            float value = model.hyperBias[(layer + 1) * 16 + neuron];
            for (unsigned input = 0; input < 16; ++input)
                value += model.hyperWeights[16 + layer * 256 + neuron * 16 + input] * scratch[input];
            scratch[16 + neuron] = value;
        }
        for (unsigned neuron = 0; neuron < 16; ++neuron)
            scratch[neuron] = amps::conditionerTanh(scratch[16 + neuron]);
    }
    for (unsigned neuron = 0; neuron < 16; ++neuron)
        state.features[neuron] = scratch[neuron];
    state.condition.targetScale = model.scaleBias;
    state.condition.targetOffset = model.offsetBias;
    for (unsigned layer = 0; layer < 2; ++layer) {
        for (unsigned feature = 0; feature < 16; ++feature) {
            for (unsigned output = 0; output < 48; ++output) {
                const auto matrixIndex = layer * 768 + feature * 48 + output;
                const auto targetIndex = layer * 48 + output;
                state.condition.targetScale[targetIndex] += state.features[feature] * model.scaleMatrix[matrixIndex];
                state.condition.targetOffset[targetIndex] += state.features[feature] * model.offsetMatrix[matrixIndex];
            }
        }
    }
}

void prepareComp(float compression, CompState& state) noexcept {
    state = CompState {};
    state.recurrent.hidden = modelData.initialHidden;
    updateCompCondition(compression, modelData, state);
}

void processCompNeuralBlock32(const float* input, float* output, CompState& state) noexcept {
    processNetworkBlock32(input, output, modelData.network, state.condition, state.recurrent);
}
} // namespace reloaded::dsp::compressor
