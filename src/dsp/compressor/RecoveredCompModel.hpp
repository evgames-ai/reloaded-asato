#pragma once
#include "RecoveredCompNetwork.hpp"

namespace reloaded::dsp::compressor {

// Trained tensors recovered from 0x1405fa1d0 and 0x1405fb330. The conditioner
// has one input, three 16-neuron layers and separate 16->96 projections.
struct CompModelData {
    NetworkWeights network;
    std::array<float, 1536> scaleMatrix {}, offsetMatrix {};
    std::array<float, 96> scaleBias {}, offsetBias {};
    std::array<float, 528> hyperWeights {};
    std::array<float, 48> hyperBias {};
    std::array<float, 16> initialHidden {};
};

struct CompState {
    NetworkCondition condition {};
    NetworkState recurrent {};
    std::array<float, 16> features {};
    std::array<float, 32> hyperScratch {};
};

const CompModelData& compModelData() noexcept;

// Native normalized compression-control value. Public parameter mapping,
// surrounding filters, blend, level and bypass are outside this neural path.
void updateCompCondition(float compression, const CompModelData&, CompState&) noexcept;
void prepareComp(float compression, CompState&) noexcept;
void processCompNeuralBlock32(const float* input, float* output, CompState&) noexcept;

} // namespace reloaded::dsp::compressor
