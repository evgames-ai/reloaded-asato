#pragma once
#include "RecoveredLeadNetwork.hpp"

namespace reloaded::dsp::amps {
template<unsigned Inputs,unsigned Layers> struct LeadStageModelData {
    NetworkWeights network; // Unused layer storage is zero; see provenance.
    std::array<float,Layers*96*32> scaleMatrix,offsetMatrix;
    std::array<float,Layers*96> scaleBias,offsetBias;
    std::array<float,Inputs*32+2048> hyperWeights;
    std::array<float,96> hyperBias;
    std::array<float,48> initialHidden;
    std::array<float,128> embeddings; // Used only by the front stage.
};
using LeadFrontModelData=LeadStageModelData<21,2>;
using LeadBackModelData=LeadStageModelData<4,1>;
struct LeadNeuralState {
    NetworkCondition condition {};
    NetworkState recurrent {};
    std::array<float,32> features {};
    std::array<float,64> hyperScratch {};
};
const LeadFrontModelData& leadFrontModelData() noexcept;
const LeadBackModelData& leadBackModelData() noexcept;
// Front: five native continuous values followed by a learned16-value
// embedding indexed by three binary controls. Public knob bindings and the
// outer lead selector/gains remain separate until their complete trace.
void updateLeadFrontCondition(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadNeuralState&) noexcept;
void updateLeadBackCondition(const std::array<float,4>& controls,LeadNeuralState&) noexcept;
void prepareLeadFront(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadNeuralState&) noexcept;
void prepareLeadBack(const std::array<float,4>& controls,LeadNeuralState&) noexcept;
void processLeadFrontBlock32(const float* input,float* output,LeadNeuralState&) noexcept;
void processLeadBackBlock32(const float* input,float* output,LeadNeuralState&) noexcept;
}
