#include "RecoveredMacLeadPath0ProjectionReset.hpp"
#include <arm_neon.h>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath0ProjectionReset requires Apple ARM64.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
template<unsigned Inputs,unsigned Layers>
void reset(const LeadStageModelData<Inputs,Layers>& model,NetworkCondition& state) noexcept {
    constexpr auto bytes=Layers*96*4;
    std::memcpy(state.targetScale.data(),model.scaleBias.data(),bytes);
    std::memcpy(state.targetOffset.data(),model.offsetBias.data(),bytes);
    std::memset(state.currentScale.data(),0,bytes);
    std::memset(state.currentOffset.data(),0,bytes);
    const auto half=vdupq_n_f32(.5f);
    for(unsigned layer=0;layer<Layers;++layer)
        for(unsigned feature=0;feature<32;++feature)
            for(unsigned output=0;output<96;output+=4){
                const auto target=layer*96+output;
                const auto weight=layer*3072+feature*96+output;
                const auto scale=vfmaq_f32(vld1q_f32(state.targetScale.data()+target),half,
                    vld1q_f32(model.scaleMatrix.data()+weight));
                const auto offset=vfmaq_f32(vld1q_f32(state.targetOffset.data()+target),half,
                    vld1q_f32(model.offsetMatrix.data()+weight));
                vst1q_f32(state.targetScale.data()+target,scale);
                vst1q_f32(state.targetOffset.data()+target,offset);
            }
}
}
void resetLeadPath0FrontProjection(const LeadFrontModelData& model,NetworkCondition& state) noexcept{reset<21,2>(model,state);}
void resetLeadPath0BackProjection(const LeadBackModelData& model,NetworkCondition& state) noexcept{reset<4,1>(model,state);}
} // namespace reloaded::dsp::amps::mac
