#include "RecoveredLeadAlternate.hpp"
#include "RecoveredD30.hpp"

namespace reloaded::dsp::amps {
namespace {
#include "LeadAlternateFrontModelData.inc"
#include "LeadAlternateBackModelData.inc"
template<unsigned Inputs>
void updateCondition(const std::array<float,Inputs>& inputs,
    const LeadAlternateModelData<Inputs>& model,LeadAlternateState& state) noexcept {
    auto& scratch=state.hyperScratch;
    for(unsigned neuron=0;neuron<32;++neuron) {
        float value=model.hyperBias[neuron];
        for(unsigned input=0;input<Inputs;++input)value+=inputs[input]*model.hyperWeights[neuron*Inputs+input];
        scratch[32+neuron]=value;
    }
    for(unsigned neuron=0;neuron<32;++neuron)scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    for(unsigned layer=0;layer<2;++layer) {
        for(unsigned neuron=0;neuron<32;++neuron) {
            float value=model.hyperBias[(layer+1)*32+neuron];
            for(unsigned input=0;input<32;++input)
                value+=scratch[input]*model.hyperWeights[Inputs*32+layer*1024+neuron*32+input];
            scratch[32+neuron]=value;
        }
        for(unsigned neuron=0;neuron<32;++neuron)scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    }
    for(unsigned neuron=0;neuron<32;++neuron)state.features[neuron]=scratch[neuron];
    state.recurrent.targetScale=model.scaleBias;
    state.recurrent.targetBias=model.offsetBias;
    for(unsigned layer=0;layer<3;++layer)
        for(unsigned feature=0;feature<32;++feature)
            for(unsigned output=0;output<48;++output) {
                const auto matrix=layer*1536+feature*48+output,target=layer*48+output;
                state.recurrent.targetScale[target]+=state.features[feature]*model.scaleMatrix[matrix];
                state.recurrent.targetBias[target]+=state.features[feature]*model.offsetMatrix[matrix];
            }
}
}
const LeadAlternateFrontModelData& leadAlternateFrontModelData() noexcept{return frontData;}
const LeadAlternateBackModelData& leadAlternateBackModelData() noexcept{return backData;}
void updateLeadAlternateFrontCondition(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadAlternateState& state) noexcept {
    std::array<float,21> inputs{};
    for(unsigned i=0;i<5;++i)inputs[i]=continuous[i];
    const unsigned category=unsigned(categories[0])+2u*unsigned(categories[1])+4u*unsigned(categories[2]);
    for(unsigned i=0;i<16;++i)inputs[5+i]=frontData.embeddings[category*16+i];
    updateCondition<21>(inputs,frontData,state);
}
void updateLeadAlternateBackCondition(const std::array<float,4>& controls,LeadAlternateState& state) noexcept {
    updateCondition<4>(controls,backData,state);
}
void prepareLeadAlternateFront(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadAlternateState& state) noexcept {
    state=LeadAlternateState{};state.recurrent.hidden=frontData.initialHidden;
    updateLeadAlternateFrontCondition(continuous,categories,state);
}
void prepareLeadAlternateBack(const std::array<float,4>& controls,LeadAlternateState& state) noexcept {
    state=LeadAlternateState{};state.recurrent.hidden=backData.initialHidden;
    updateLeadAlternateBackCondition(controls,state);
}
void processLeadAlternateFrontBlock32(float* samples,LeadAlternateState& state) noexcept {
    drives::processRecurrentBlock32(samples,frontData.network,state.recurrent);
}
void processLeadAlternateBackBlock32(float* samples,LeadAlternateState& state) noexcept {
    drives::processRecurrentBlock32(samples,backData.network,state.recurrent);
}
}
