#include "RecoveredMacLeadPath1Network.hpp"
#include <arm_neon.h>
#include <cstdint>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath1Network requires Apple ARM64 NEON.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
float fromBits(std::uint32_t w)noexcept{float f;std::memcpy(&f,&w,4);return f;}
struct Rational {float32x4_t p,q;};
//16a2994..16a29d8 and the subsequent identical polynomial chains.
Rational polynomial(float32x4_t x)noexcept{
    const auto z=vmulq_f32(x,x);
    auto p=vfmaq_f32(vdupq_n_f32(fromBits(0x3b0cc353)),vdupq_n_f32(fromBits(0x36616fad)),z);
    p=vfmaq_f32(vdupq_n_f32(fromBits(0x3df8e2a6)),z,p);
    p=vfmaq_f32(vdupq_n_f32(fromBits(0x3f7fff38)),z,p);
    auto q=vfmaq_f32(vdupq_n_f32(fromBits(0x3ca7961c)),vdupq_n_f32(fromBits(0x3906fbc3)),z);
    q=vfmaq_f32(vdupq_n_f32(fromBits(0x3ee8de5c)),z,q);
    q=vfmaq_f32(vdupq_n_f32(1.f),z,q);
    return {p,q};
}
float32x4_t clampEight(float32x4_t x)noexcept{
    return vminq_f32(vmaxq_f32(x,vdupq_n_f32(-8.f)),vdupq_n_f32(8.f));
}
float32x4_t sigmoid(float32x4_t sum)noexcept{
    const auto half=vdupq_n_f32(.5f);
    const auto x=clampEight(vmulq_f32(sum,half));const auto pq=polynomial(x);
    const auto r0=vrecpeq_f32(pq.q);
    const auto e1=vrecpsq_f32(pq.q,r0);const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.q,r1);
    //16a29ec..16a29fc: half is multiplied into x before reciprocal products.
    const auto xHalf=vmulq_f32(x,half);
    const auto partial=vmulq_f32(xHalf,r1);
    const auto t=vmulq_f32(e2,partial);
    return vfmaq_f32(half,pq.p,t);
}
float32x4_t updatedHidden(float32x4_t incoming,float32x4_t recurrent,
    float32x4_t reset,float32x4_t update,float32x4_t old)noexcept{
    const auto x=clampEight(vfmaq_f32(incoming,recurrent,reset));
    const auto pq=polynomial(x);const auto r0=vrecpeq_f32(pq.q);
    const auto e1=vrecpsq_f32(pq.q,r0);const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.q,r1);
    const auto partial=vmulq_f32(x,r1);const auto t=vmulq_f32(e2,partial);
    const auto inverse=vsubq_f32(vdupq_n_f32(1.f),update);
    //16a2bac..16a2bb8: candidate subtraction and hidden update stay fused.
    const auto delta=vfmaq_f32(vnegq_f32(old),pq.p,t);
    return vfmaq_f32(old,inverse,delta);
}
float pairwiseFour(float32x4_t products)noexcept{
    return vpadds_f32(vget_low_f32(vpaddq_f32(products,products)));
}
} // namespace

void processLeadPath1NetworkBlock32(const float* input,float* output,
    const drives::RecurrentWeights& w,drives::RecurrentState& state,
    LeadPath1NetworkScratch& scratch,float conditionStep)noexcept{
    const auto rate=vdupq_n_f32(conditionStep);auto& hidden=state.hidden;
    for(unsigned frame=0;frame<32;++frame){
        //16a20ec..16a244c: all144 coefficient pairs advance before this sample.
        for(unsigned i=0;i<144;i+=4){
            const auto a=vld1q_f32(state.scale.data()+i),b=vld1q_f32(state.bias.data()+i);
            const auto da=vsubq_f32(vld1q_f32(state.targetScale.data()+i),a);
            const auto db=vsubq_f32(vld1q_f32(state.targetBias.data()+i),b);
            vst1q_f32(state.scale.data()+i,vfmaq_f32(a,da,rate));
            vst1q_f32(state.bias.data()+i,vfmaq_f32(b,db,rate));
        }
        const float sample=input[frame];
        for(unsigned layer=0;layer<3;++layer){
            const unsigned base=layer*48;
            std::memcpy(scratch.data(),w.biases.data()+base,192);
            if(layer==0)for(unsigned gate=0;gate<24;gate+=4)
                vst1q_f32(scratch.data()+gate,vfmaq_n_f32(vld1q_f32(scratch.data()+gate),
                    vld1q_f32(w.input.data()+gate),sample));
            //16a2500..16a2848; upper16a2cac..16a2dd0. Each gate has eight
            // ascending input-neuron FMAs; upper input uses newly updated lower
            // hidden, recurrent input uses the old current-layer hidden.
            for(unsigned neuron=0;neuron<8;++neuron){
                const auto h=hidden[layer*8+neuron];
                const auto wb=layer?((layer-1)*192+neuron*24):neuron*24;
                const auto* recurrent=layer?w.recurrentHigher.data():w.recurrentFirst.data();
                for(unsigned gate=0;gate<24;gate+=4){
                    if(layer)vst1q_f32(scratch.data()+gate,
                        vfmaq_n_f32(vld1q_f32(scratch.data()+gate),vld1q_f32(w.inputHigher.data()+wb+gate),
                            hidden[(layer-1)*8+neuron]));
                    vst1q_f32(scratch.data()+24+gate,
                        vfmaq_n_f32(vld1q_f32(scratch.data()+24+gate),vld1q_f32(recurrent+wb+gate),h));
                }
            }
            for(unsigned gate=0;gate<48;gate+=4)
                vst1q_f32(scratch.data()+gate,
                    vfmaq_f32(vld1q_f32(state.bias.data()+base+gate),vld1q_f32(state.scale.data()+base+gate),
                        vld1q_f32(scratch.data()+gate)));
            for(unsigned gate=0;gate<16;gate+=4)
                vst1q_f32(scratch.data()+48+gate,
                    sigmoid(vaddq_f32(vld1q_f32(scratch.data()+24+gate),vld1q_f32(scratch.data()+gate))));
            for(unsigned neuron=0;neuron<8;neuron+=4)
                vst1q_f32(hidden.data()+layer*8+neuron,
                    updatedHidden(vld1q_f32(scratch.data()+16+neuron),vld1q_f32(scratch.data()+40+neuron),
                        vld1q_f32(scratch.data()+48+neuron),vld1q_f32(scratch.data()+56+neuron),
                        vld1q_f32(hidden.data()+layer*8+neuron)));
        }
        //16a3228..16a3260: two four-product reductions. Bias is added between
        // them, and the second group's sum is the final ADD's first operand.
        const auto a=pairwiseFour(vmulq_f32(vld1q_f32(hidden.data()+16),vld1q_f32(w.output.data())));
        const auto b=pairwiseFour(vmulq_f32(vld1q_f32(hidden.data()+20),vld1q_f32(w.output.data()+4)));
        const float first=a+w.outputBias;
        output[frame]=b+first;
    }
}
} // namespace reloaded::dsp::amps::mac
