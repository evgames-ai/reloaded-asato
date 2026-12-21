#include "RecoveredMacCompNumerics.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This proposed Mac compressor numeric leaf requires Apple ARM64 NEON.
#endif

namespace reloaded::dsp::compressor::mac {
namespace {
float fromBits(std::uint32_t word) noexcept {
    // Only an OWN literal word is copied, never a captured Source pointer.
    float value;std::memcpy(&value,&word,sizeof(value));return value;
}
float fused(float a,float b,float addend) noexcept {
    float result;
    asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(result):"w"(a),"w"(b),"w"(addend));
    return result;
}
float add(float a,float b) noexcept {
    float result;asm volatile("fadd %s0, %s1, %s2":"=w"(result):"w"(a),"w"(b));return result;
}
std::uint64_t currentFpcr() noexcept {
    std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value)::"memory");return value;
}
template<std::size_t N>bool finite(const std::array<float,N>& values) noexcept {
    for(float v:values)if(!std::isfinite(v))return false;
    return true;
}
// OWN accessible-object range checks only. No Source layout or pointer decode.
struct Span {std::uintptr_t begin=0,end=0;bool valid=false;};
Span span(const void* address,std::size_t bytes) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(address);
    if(!address||bytes>std::numeric_limits<std::uintptr_t>::max()-begin)return {};
    return {begin,begin+bytes,true};
}
template<class T>Span span(const T& owner) noexcept {return span(&owner,sizeof(owner));}
bool overlap(Span a,Span b) noexcept {return a.begin<b.end&&b.begin<a.end;}
bool independent(std::initializer_list<Span> reads,std::initializer_list<Span> writes) noexcept {
    for(auto r:reads)if(!r.valid)return false;
    for(auto a=writes.begin();a!=writes.end();++a) {
        if(!a->valid)return false;
        for(auto b=a+1;b!=writes.end();++b)if(overlap(*a,*b))return false;
        for(auto r:reads)if(overlap(*a,r))return false;
    }
    return true;
}
bool finite(const NetworkWeights& w) noexcept {
    return finite(w.inputFirst)&&finite(w.recurrentFirst)&&finite(w.inputSecond)
        &&finite(w.recurrentSecond)&&finite(w.output)&&finite(w.biases)&&std::isfinite(w.outputBias);
}
float32x4_t literal(std::uint32_t word) noexcept {return vdupq_n_f32(fromBits(word));}
struct Rational {float32x4_t numerator,denominator;};
Rational horner(float32x4_t x) noexcept {
    // Constants68dc..691c; graph7220..725c and repeated gate/candidate arms.
    const auto z=vmulq_f32(x,x);
    auto p=vfmaq_f32(literal(0x3b0cc353u),literal(0x36616fadu),z);
    p=vfmaq_f32(literal(0x3df8e2a6u),z,p);
    p=vfmaq_f32(literal(0x3f7fff38u),z,p);
    auto q=vfmaq_f32(literal(0x3ca7961cu),literal(0x3906fbc3u),z);
    q=vfmaq_f32(literal(0x3ee8de5cu),z,q);
    q=vfmaq_f32(vdupq_n_f32(1.f),z,q);
    return {p,q};
}
float32x4_t clampEight(float32x4_t x) noexcept {
    // MOVI68d4/68d8: c1000000/41000000, i.e. -8/+8.
    return vminq_f32(vmaxq_f32(x,literal(0xc1000000u)),literal(0x41000000u));
}
float32x4_t sigmoid4(float32x4_t sum) noexcept {
    //7208..7280: the extra half multiply occurs BEFORE reciprocal products.
    const auto half=vdupq_n_f32(.5f);
    const auto x=clampEight(vmulq_f32(sum,half));
    const auto pq=horner(x);
    const auto r0=vrecpeq_f32(pq.denominator);
    const auto e1=vrecpsq_f32(pq.denominator,r0);
    const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.denominator,r1);
    const auto partial=vmulq_f32(vmulq_f32(x,half),r1);
    const auto ratio=vmulq_f32(e2,partial);
    return vfmaq_f32(half,pq.numerator,ratio);
}
float32x4_t hidden4(float32x4_t incoming,float32x4_t recurrent,
                   float32x4_t reset,float32x4_t update,float32x4_t old) noexcept {
    //73cc..7440; second layer78fc..7970. Candidate is NOT rounded separately.
    const auto candidateInput=vfmaq_f32(incoming,recurrent,reset);
    const auto x=clampEight(candidateInput);
    const auto pq=horner(x);
    const auto r0=vrecpeq_f32(pq.denominator);
    const auto e1=vrecpsq_f32(pq.denominator,r0);
    const auto r1=vmulq_f32(e1,r0);
    const auto e2=vrecpsq_f32(pq.denominator,r1);
    const auto ratio=vmulq_f32(e2,vmulq_f32(x,r1));
    const auto inverseUpdate=vsubq_f32(vdupq_n_f32(1.f),update);
    const auto delta=vfmaq_f32(vnegq_f32(old),pq.numerator,ratio);
    return vfmaq_f32(old,inverseUpdate,delta);
}
float pairwiseFour(float32x4_t values) noexcept {
    const auto pairs=vpaddq_f32(values,values);
    return vpadds_f32(vget_low_f32(pairs));
}
} // namespace

bool supportsCurrentFpEnvironment() noexcept {
    const auto fp=currentFpcr();return fp==0||fp==(std::uint64_t{1}<<24);
}
bool conditionFeatures(float compression,const ConditionerWeightsView& w,
                       std::array<float,16>& features,std::array<float,32>& scratch,
                       const ConditionerActivationProvider& activation) noexcept {
    if(!supportsCurrentFpEnvironment()||!activation.evaluate||!std::isfinite(compression)
       ||!finite(w.weights)||!finite(w.biases)
       ||!independent({span(w.weights),span(w.biases),span(activation)},
                       {span(features),span(scratch)}))return false;
    const auto callerFp=currentFpcr();
    //86c0..8840: bias then one FMADD, all16 preactivations before provider.
    for(unsigned j=0;j<16;++j)scratch[16+j]=fused(compression,w.weights[j],w.biases[j]);
    for(unsigned layer=0;layer<3;++layer) {
        if(layer) {
            //8abc..8b80 /8c00..8ddc: neuron-major, inputs0..15 in order.
            for(unsigned j=0;j<16;++j) {
                float value=w.biases[layer*16+j];
                for(unsigned i=0;i<16;++i)
                    value=fused(scratch[i],w.weights[16+(layer-1)*256+j*16+i],value);
                scratch[16+j]=value;
            }
        }
        for(unsigned j=0;j<16;++j) {
            float value;
            if(!std::isfinite(scratch[16+j])
               ||!activation.evaluate(activation.context,scratch[16+j],value)
               ||!std::isfinite(value)||currentFpcr()!=callerFp)return false;
            scratch[j]=value;
        }
    }
    //8df8..8e74; no hidden or condition mutation/reset is implied.
    for(unsigned j=0;j<16;++j)features[j]=scratch[j];
    return true;
}
bool projectConditionTargets(const std::array<float,16>& features,
                             const ProjectionWeightsView& w,NetworkCondition& condition) noexcept {
    if(!supportsCurrentFpEnvironment()||!finite(features)||!finite(w.scaleMatrix)||!finite(w.offsetMatrix)
       ||!finite(w.scaleBias)||!finite(w.offsetBias)
       ||!independent({span(features),span(w.scaleMatrix),span(w.offsetMatrix),span(w.scaleBias),span(w.offsetBias)},
                       {span(condition)}))return false;
    //8ebc..8ed8: two384-byte copies, represented by typed OWN assignments.
    condition.targetScale=w.scaleBias;condition.targetOffset=w.offsetBias;
    for(unsigned layer=0;layer<2;++layer)for(unsigned feature=0;feature<16;++feature)
        for(unsigned out=0;out<48;out+=4) {
            const unsigned row=layer*768+feature*48+out,index=layer*48+out;
            vst1q_f32(condition.targetScale.data()+index,
                vfmaq_f32(vld1q_f32(condition.targetScale.data()+index),
                          vdupq_n_f32(features[feature]),vld1q_f32(w.scaleMatrix.data()+row)));
            vst1q_f32(condition.targetOffset.data()+index,
                vfmaq_f32(vld1q_f32(condition.targetOffset.data()+index),
                          vdupq_n_f32(features[feature]),vld1q_f32(w.offsetMatrix.data()+row)));
        }
    return finite(condition.targetScale)&&finite(condition.targetOffset);
}
bool processNetworkBlock32(const float* input,float* output,const NetworkWeights& w,
                           NetworkCondition& condition,NetworkState& state) noexcept {
    const auto audio=span(input,128),result=span(output,128);
    if(!supportsCurrentFpEnvironment()||!audio.valid||!result.valid
       ||(audio.begin&3u)||(result.begin&3u)||!finite(w)||!finite(condition.targetScale)
       ||!finite(condition.targetOffset)||!finite(condition.currentScale)||!finite(condition.currentOffset)
       ||!finite(state.hidden))return false;
    if(input==output) {
        if(!independent({span(w)},{span(condition),span(state),result}))return false;
    } else if(!independent({span(w),audio},{span(condition),span(state),result}))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(input[i]))return false;
    const auto smooth=literal(0x3a83126fu);
    for(unsigned frame=0;frame<32;++frame) {
        //6928..6cdc:96 independent FSUB then FMLA pairs, once per frame.
        for(unsigned i=0;i<96;i+=4) {
            const auto scale=vld1q_f32(condition.currentScale.data()+i);
            const auto offset=vld1q_f32(condition.currentOffset.data()+i);
            const auto ds=vsubq_f32(vld1q_f32(condition.targetScale.data()+i),scale);
            const auto db=vsubq_f32(vld1q_f32(condition.targetOffset.data()+i),offset);
            vst1q_f32(condition.currentScale.data()+i,vfmaq_f32(scale,smooth,ds));
            vst1q_f32(condition.currentOffset.data()+i,vfmaq_f32(offset,smooth,db));
        }
        const float sample=input[frame];
        for(unsigned layer=0;layer<2;++layer) {
            auto& linear=state.scratch;
            const unsigned base=layer*48;
            for(unsigned j=0;j<48;++j)linear[j]=w.biases[base+j];
            if(layer==0)for(unsigned j=0;j<24;j+=4)
                vst1q_f32(linear.data()+j,vfmaq_n_f32(vld1q_f32(linear.data()+j),
                             vld1q_f32(w.inputFirst.data()+j),sample));
            for(unsigned i=0;i<8;++i) {
                const float h=state.hidden[layer*8+i];
                const auto& recurrent=layer==0?w.recurrentFirst:w.recurrentSecond;
                for(unsigned j=0;j<24;j+=4) {
                    if(layer)vst1q_f32(linear.data()+j,
                        vfmaq_n_f32(vld1q_f32(linear.data()+j),
                                    vld1q_f32(w.inputSecond.data()+i*24+j),state.hidden[i]));
                    vst1q_f32(linear.data()+24+j,
                        vfmaq_n_f32(vld1q_f32(linear.data()+24+j),
                                    vld1q_f32(recurrent.data()+i*24+j),h));
                }
            }
            for(unsigned j=0;j<48;j+=4)
                vst1q_f32(linear.data()+j,
                    vfmaq_f32(vld1q_f32(condition.currentOffset.data()+base+j),
                                vld1q_f32(condition.currentScale.data()+base+j),vld1q_f32(linear.data()+j)));
            for(unsigned j=0;j<16;j+=4)
                vst1q_f32(linear.data()+48+j,
                    sigmoid4(vaddq_f32(vld1q_f32(linear.data()+24+j),vld1q_f32(linear.data()+j))));
            for(unsigned j=0;j<8;j+=4)
                vst1q_f32(state.hidden.data()+layer*8+j,
                    hidden4(vld1q_f32(linear.data()+16+j),vld1q_f32(linear.data()+40+j),
                            vld1q_f32(linear.data()+48+j),vld1q_f32(linear.data()+56+j),
                            vld1q_f32(state.hidden.data()+layer*8+j)));
        }
        //79ec..7a20: pairwiseFour(group0)+bias, then group1+that partial.
        const float first=pairwiseFour(vmulq_f32(vld1q_f32(state.hidden.data()+8),vld1q_f32(w.output.data())));
        const float partial=add(first,w.outputBias);
        const float second=pairwiseFour(vmulq_f32(vld1q_f32(state.hidden.data()+12),vld1q_f32(w.output.data()+4)));
        output[frame]=add(second,partial);
        if(!std::isfinite(output[frame])||!finite(state.hidden)||!finite(state.scratch))return false;
    }
    return finite(condition.currentScale)&&finite(condition.currentOffset);
}
} // namespace reloaded::dsp::compressor::mac
