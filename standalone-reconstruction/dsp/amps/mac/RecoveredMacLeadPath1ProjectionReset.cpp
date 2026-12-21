#include "RecoveredMacLeadPath1ProjectionReset.hpp"
#include <arm_neon.h>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath1ProjectionReset requires Apple ARM64 NEON.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
void copyTargetBiases(const LeadPath1ProjectionView& m,drives::RecurrentState& s)noexcept{
    std::memcpy(s.targetScale.data(),m.scaleBias.data(),576);
    std::memcpy(s.targetBias.data(),m.offsetBias.data(),576);
}
template<class Feature>
void accumulate(const LeadPath1ProjectionView& m,drives::RecurrentState& s,Feature feature)noexcept{
    for(unsigned layer=0;layer<3;++layer)
        for(unsigned f=0;f<32;++f){
            const auto value=vdupq_n_f32(feature(f));
            for(unsigned k=0;k<48;k+=4){
                const auto target=layer*48+k,weight=layer*1536+f*48+k;
                const auto a=vfmaq_f32(vld1q_f32(s.targetScale.data()+target),value,vld1q_f32(m.scaleMatrix.data()+weight));
                const auto b=vfmaq_f32(vld1q_f32(s.targetBias.data()+target),value,vld1q_f32(m.offsetMatrix.data()+weight));
                vst1q_f32(s.targetScale.data()+target,a);vst1q_f32(s.targetBias.data()+target,b);
            }
        }
}
}
void projectLeadPath1Features(const LeadPath1ProjectionView& m,
    const std::array<float,32>& f,drives::RecurrentState& s)noexcept{
    copyTargetBiases(m,s);accumulate(m,s,[&f](unsigned i){return f[i];});
}
void resetLeadPath1Projection(const LeadPath1ProjectionView& m,drives::RecurrentState& s)noexcept{
    copyTargetBiases(m,s);
    std::memset(s.scale.data(),0,576);std::memset(s.bias.data(),0,576);
    accumulate(m,s,[](unsigned){return .5f;});
}
} // namespace reloaded::dsp::amps::mac
