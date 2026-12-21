#include "RecoveredMacLeadPath0Network.hpp"
#include <arm_neon.h>
#include <bit>
#include <cstdint>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath0Network requires Apple ARM64 NEON.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
float bits(std::uint32_t word) noexcept{return std::bit_cast<float>(word);}
struct Rational{float32x4_t p,q;};
Rational polynomial(float32x4_t x) noexcept{
    const auto z=vmulq_f32(x,x);
    auto p=vfmaq_f32(vdupq_n_f32(bits(0x3b0cc353)),vdupq_n_f32(bits(0x36616fad)),z);
    p=vfmaq_f32(vdupq_n_f32(bits(0x3df8e2a6)),z,p);
    p=vfmaq_f32(vdupq_n_f32(bits(0x3f7fff38)),z,p);
    auto q=vfmaq_f32(vdupq_n_f32(bits(0x3ca7961c)),vdupq_n_f32(bits(0x3906fbc3)),z);
    q=vfmaq_f32(vdupq_n_f32(bits(0x3ee8de5c)),z,q);
    q=vfmaq_f32(vdupq_n_f32(1.f),z,q);
    return {p,q};
}
float32x4_t clampEight(float32x4_t x) noexcept{
    return vminq_f32(vmaxq_f32(x,vdupq_n_f32(-8.f)),vdupq_n_f32(8.f));
}
float32x4_t sigmoid(float32x4_t sum) noexcept{
    const auto half=vdupq_n_f32(.5f);
    const auto x=clampEight(vmulq_f32(sum,half));const auto pq=polynomial(x);
    const auto r0=vrecpeq_f32(pq.q);
    const auto e1=vrecpsq_f32(pq.q,r0);const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.q,r1);
    const auto xHalf=vmulq_f32(x,half);
    const auto partial=vmulq_f32(xHalf,r1);
    const auto t=vmulq_f32(e2,partial);
    return vfmaq_f32(half,pq.p,t);
}
float32x4_t updated(float32x4_t incoming,float32x4_t recurrent,float32x4_t reset,
    float32x4_t update,float32x4_t old) noexcept{
    const auto x=clampEight(vfmaq_f32(incoming,recurrent,reset));const auto pq=polynomial(x);
    const auto r0=vrecpeq_f32(pq.q);
    const auto e1=vrecpsq_f32(pq.q,r0);const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.q,r1);
    const auto partial=vmulq_f32(x,r1);const auto t=vmulq_f32(e2,partial);
    const auto inverse=vsubq_f32(vdupq_n_f32(1.f),update);
    const auto delta=vfmaq_f32(vnegq_f32(old),pq.p,t);
    return vfmaq_f32(old,inverse,delta);
}
float pairwise(float32x4_t products) noexcept{
    return vpadds_f32(vget_low_f32(vpaddq_f32(products,products)));
}
template<unsigned Layers>
void process(const float* input,float* output,const NetworkWeights& weights,
    NetworkCondition& condition,NetworkState& state) noexcept{
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const auto smooth=vdupq_n_f32(bits(0x3a83126f));
    auto& h=state.hidden;auto& scratch=state.scratch;
    for(unsigned frame=0;frame<32;++frame){
        // Source front16ab704/758 and back16ace0c: only the active prefixes.
        for(unsigned i=0;i<Layers*96;i+=4){
            const auto s=vld1q_f32(condition.currentScale.data()+i);
            const auto b=vld1q_f32(condition.currentOffset.data()+i);
            const auto ds=vsubq_f32(vld1q_f32(condition.targetScale.data()+i),s);
            const auto db=vsubq_f32(vld1q_f32(condition.targetOffset.data()+i),b);
            vst1q_f32(condition.currentScale.data()+i,vfmaq_f32(s,smooth,ds));
            vst1q_f32(condition.currentOffset.data()+i,vfmaq_f32(b,smooth,db));
        }
        const float sample=input[frame];
        for(unsigned layer=0;layer<Layers;++layer){
            const unsigned base=layer*96;
            std::memcpy(scratch.data(),weights.biases.data()+base,384);
            if(layer==0)for(unsigned gate=0;gate<48;gate+=4)
                vst1q_f32(scratch.data()+gate,vfmaq_n_f32(vld1q_f32(scratch.data()+gate),
                    vld1q_f32(weights.input.data()+gate),sample));
            for(unsigned neuron=0;neuron<16;++neuron){
                const float old=h[layer*16+neuron];
                const unsigned wb=layer?(layer-1)*768+neuron*48:neuron*48;
                const float* recurrent=layer?weights.recurrentUpper.data():weights.recurrentFirst.data();
                for(unsigned gate=0;gate<48;gate+=4){
                    if(layer)vst1q_f32(scratch.data()+gate,vfmaq_n_f32(vld1q_f32(scratch.data()+gate),
                        vld1q_f32(weights.inputUpper.data()+wb+gate),h[(layer-1)*16+neuron]));
                    vst1q_f32(scratch.data()+48+gate,vfmaq_n_f32(vld1q_f32(scratch.data()+48+gate),
                        vld1q_f32(recurrent+wb+gate),old));
                }
            }
            for(unsigned gate=0;gate<96;gate+=4)
                vst1q_f32(scratch.data()+gate,vfmaq_f32(vld1q_f32(condition.currentOffset.data()+base+gate),
                    vld1q_f32(condition.currentScale.data()+base+gate),vld1q_f32(scratch.data()+gate)));
            for(unsigned gate=0;gate<32;gate+=4)
                vst1q_f32(scratch.data()+96+gate,
                    sigmoid(vaddq_f32(vld1q_f32(scratch.data()+48+gate),vld1q_f32(scratch.data()+gate))));
            for(unsigned neuron=0;neuron<16;neuron+=4)
                vst1q_f32(h.data()+layer*16+neuron,updated(vld1q_f32(scratch.data()+32+neuron),
                    vld1q_f32(scratch.data()+80+neuron),vld1q_f32(scratch.data()+96+neuron),
                    vld1q_f32(scratch.data()+112+neuron),vld1q_f32(h.data()+layer*16+neuron)));
        }
        float sums[4];
        for(unsigned group=0;group<4;++group)
            sums[group]=pairwise(vmulq_f32(vld1q_f32(h.data()+(Layers-1)*16+group*4),
                vld1q_f32(weights.output.data()+group*4)));
        // Source16acc2c..84 /16ad884..dc: exact four-group reduction tree.
        float result=sums[0]+weights.outputBias;
        const float middle=sums[1]+sums[2];
        result=result+middle;output[frame]=sums[3]+result;
    }
}
}
void processLeadPath0FrontNetworkBlock32(const float* input,float* output,const NetworkWeights& model,
    NetworkCondition& condition,NetworkState& state) noexcept{process<2>(input,output,model,condition,state);}
void processLeadPath0BackNetworkBlock32(const float* input,float* output,const NetworkWeights& model,
    NetworkCondition& condition,NetworkState& state) noexcept{process<1>(input,output,model,condition,state);}
} // namespace reloaded::dsp::amps::mac
