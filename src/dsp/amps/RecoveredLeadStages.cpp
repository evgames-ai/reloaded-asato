#include "RecoveredLeadStages.hpp"
#include "RecoveredD30.hpp"

namespace reloaded::dsp::amps {
namespace {
#include "LeadFrontModelData.inc"
#include "LeadBackModelData.inc"
template<unsigned Inputs,unsigned Layers>
void updateCondition(const std::array<float,Inputs>& inputs,
    const LeadStageModelData<Inputs,Layers>& model,LeadNeuralState& state) noexcept {
    auto& scratch=state.hyperScratch;
    for(unsigned neuron=0;neuron<32;++neuron) {
        float value=model.hyperBias[neuron];
        for(unsigned input=0;input<Inputs;++input) value+=inputs[input]*model.hyperWeights[neuron*Inputs+input];
        scratch[32+neuron]=value;
    }
    for(unsigned neuron=0;neuron<32;++neuron) scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    for(unsigned layer=0;layer<2;++layer) {
        for(unsigned neuron=0;neuron<32;++neuron) {
            float value=model.hyperBias[(layer+1)*32+neuron];
            for(unsigned input=0;input<32;++input)
                value+=scratch[input]*model.hyperWeights[Inputs*32+layer*1024+neuron*32+input];
            scratch[32+neuron]=value;
        }
        for(unsigned neuron=0;neuron<32;++neuron) scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    }
    state.features=std::array<float,32>{};
    for(unsigned neuron=0;neuron<32;++neuron) state.features[neuron]=scratch[neuron];
    for(unsigned i=0;i<Layers*96;++i) {
        state.condition.targetScale[i]=model.scaleBias[i];
        state.condition.targetOffset[i]=model.offsetBias[i];
    }
    for(unsigned layer=0;layer<Layers;++layer)
        for(unsigned feature=0;feature<32;++feature)
            for(unsigned output=0;output<96;++output) {
                const auto matrix=layer*3072+feature*96+output,target=layer*96+output;
                state.condition.targetScale[target]+=state.features[feature]*model.scaleMatrix[matrix];
                state.condition.targetOffset[target]+=state.features[feature]*model.offsetMatrix[matrix];
            }
}
}
const LeadFrontModelData& leadFrontModelData() noexcept{return frontData;}
const LeadBackModelData& leadBackModelData() noexcept{return backData;}
void updateLeadFrontCondition(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadNeuralState& state) noexcept {
    std::array<float,21> inputs{};
    for(unsigned i=0;i<5;++i)inputs[i]=continuous[i];
    const unsigned category=unsigned(categories[0])+2u*unsigned(categories[1])+4u*unsigned(categories[2]);
    for(unsigned i=0;i<16;++i)inputs[5+i]=frontData.embeddings[category*16+i];
    updateCondition<21,2>(inputs,frontData,state);
}
void updateLeadBackCondition(const std::array<float,4>& controls,LeadNeuralState& state) noexcept {
    updateCondition<4,1>(controls,backData,state);
}
void prepareLeadFront(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadNeuralState& state) noexcept {
    state=LeadNeuralState{};state.recurrent.hidden=frontData.initialHidden;
    updateLeadFrontCondition(continuous,categories,state);
}
void prepareLeadBack(const std::array<float,4>& controls,LeadNeuralState& state) noexcept {
    state=LeadNeuralState{};state.recurrent.hidden=backData.initialHidden;
    updateLeadBackCondition(controls,state);
}
void processLeadFrontBlock32(const float* input,float* output,LeadNeuralState& state) noexcept {
    processLeadTwoLayerBlock32(input,output,frontData.network,state.condition,state.recurrent);
}
void processLeadBackBlock32(const float* input,float* output,LeadNeuralState& state) noexcept {
    processLeadSingleLayerBlock32(input,output,backData.network,state.condition,state.recurrent);
}
}
