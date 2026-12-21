#include "RecoveredMacLeadPath1Conditioner.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath1Conditioner requires Apple ARM64 and normal libSystem tanhf.
#endif

namespace reloaded::dsp::amps::mac {
bool updateLeadPath1FrontCondition(const LeadPath1FrontInputs& inputs,
    const LeadAlternateFrontModelData& model,LeadAlternateState& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(float value:inputs)
        if(!std::isfinite(value))return false;

    auto& scratch=state.hyperScratch;
    //16b1e18..16b1f7c: each row starts at bias, then21 ascending FMADDs.
    for(unsigned output=0;output<32;++output) {
        float acc=model.hyperBias[output];
        for(unsigned input=0;input<21;++input)
            acc=std::fma(inputs[input],model.hyperWeights[output*21+input],acc);
        scratch[32+output]=acc;
    }
    for(unsigned output=0;output<32;++output)
        scratch[output]=::tanhf(scratch[32+output]);

    //16b239c..16b2554 and16b217c..16b2398, twice. No dot-product reduction.
    for(unsigned layer=0;layer<2;++layer) {
        for(unsigned output=0;output<32;++output) {
            float acc=model.hyperBias[(layer+1)*32+output];
            for(unsigned input=0;input<32;++input)
                acc=std::fma(scratch[input],
                    model.hyperWeights[672+layer*1024+output*32+input],acc);
            scratch[32+output]=acc;
        }
        for(unsigned output=0;output<32;++output)
            scratch[output]=::tanhf(scratch[32+output]);
    }
    std::memcpy(state.features.data(),scratch.data(),128);
    //16ae8bc..16ae8d8: target bias copies. Current coefficients are untouched.
    std::memcpy(state.recurrent.targetScale.data(),model.scaleBias.data(),576);
    std::memcpy(state.recurrent.targetBias.data(),model.offsetBias.data(),576);
    //16ae8dc..16aec94: three48-target chunks,32 features ascending,4 lanes.
    for(unsigned layer=0;layer<3;++layer)
        for(unsigned feature=0;feature<32;++feature) {
            const auto value=vdupq_n_f32(state.features[feature]);
            for(unsigned output=0;output<48;output+=4) {
                const auto target=layer*48+output;
                const auto weight=layer*1536+feature*48+output;
                const auto scale=vfmaq_f32(vld1q_f32(state.recurrent.targetScale.data()+target),
                    value,vld1q_f32(model.scaleMatrix.data()+weight));
                const auto offset=vfmaq_f32(vld1q_f32(state.recurrent.targetBias.data()+target),
                    value,vld1q_f32(model.offsetMatrix.data()+weight));
                vst1q_f32(state.recurrent.targetScale.data()+target,scale);
                vst1q_f32(state.recurrent.targetBias.data()+target,offset);
            }
        }
    return true;
}
} // namespace reloaded::dsp::amps::mac
