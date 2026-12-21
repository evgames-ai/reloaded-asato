#include "RecoveredMacLeadPath0Conditioner.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath0Conditioner requires Apple ARM64 and libSystem tanhf.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
template<unsigned Inputs,unsigned Layers>
bool condition(const std::array<float,Inputs>& raw,
    const LeadStageModelData<Inputs,Layers>& model,LeadNeuralState& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(float value:raw)if(!std::isfinite(value))return false;
    auto& scratch=state.hyperScratch;
    for(unsigned output=0;output<32;++output){
        float acc=model.hyperBias[output];
        for(unsigned input=0;input<Inputs;++input)
            acc=std::fma(raw[input],model.hyperWeights[output*Inputs+input],acc);
        scratch[32+output]=acc;
    }
    for(unsigned output=0;output<32;++output)scratch[output]=::tanhf(scratch[32+output]);
    for(unsigned layer=0;layer<2;++layer){
        for(unsigned output=0;output<32;++output){
            float acc=model.hyperBias[(layer+1)*32+output];
            for(unsigned input=0;input<32;++input)
                acc=std::fma(scratch[input],
                    model.hyperWeights[Inputs*32+layer*1024+output*32+input],acc);
            scratch[32+output]=acc;
        }
        for(unsigned output=0;output<32;++output)scratch[output]=::tanhf(scratch[32+output]);
    }
    std::memcpy(state.features.data(),scratch.data(),128);
    auto& targets=state.condition;
    std::memcpy(targets.targetScale.data(),model.scaleBias.data(),Layers*96*4);
    std::memcpy(targets.targetOffset.data(),model.offsetBias.data(),Layers*96*4);
    // Source16aa858..16aa970 (front) and16aab50..16aabe0 (back).
    // Exactly96 target lanes per layer, not the path1 projector's48.
    for(unsigned layer=0;layer<Layers;++layer)
        for(unsigned feature=0;feature<32;++feature){
            const auto value=vdupq_n_f32(state.features[feature]);
            for(unsigned output=0;output<96;output+=4){
                const auto target=layer*96+output;
                const auto weight=layer*3072+feature*96+output;
                const auto scale=vfmaq_f32(vld1q_f32(targets.targetScale.data()+target),value,
                    vld1q_f32(model.scaleMatrix.data()+weight));
                const auto offset=vfmaq_f32(vld1q_f32(targets.targetOffset.data()+target),value,
                    vld1q_f32(model.offsetMatrix.data()+weight));
                vst1q_f32(targets.targetScale.data()+target,scale);
                vst1q_f32(targets.targetOffset.data()+target,offset);
            }
        }
    return true;
}
}
bool updateLeadPath0FrontCondition(const LeadPath0FrontInputs& raw,
    const LeadFrontModelData& model,LeadNeuralState& state) noexcept {
    return condition<21,2>(raw,model,state);
}
bool updateLeadPath0BackCondition(const LeadPath0BackInputs& raw,
    const LeadBackModelData& model,LeadNeuralState& state) noexcept {
    return condition<4,1>(raw,model,state);
}
} // namespace reloaded::dsp::amps::mac
