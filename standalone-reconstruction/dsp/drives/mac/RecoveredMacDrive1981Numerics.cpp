#include "RecoveredMacDrive1981Numerics.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#if !defined(__APPLE__) || !defined(__aarch64__)
#error This isolated OWN1981 numeric leaf requires Apple ARM64.
#endif
namespace reloaded::dsp::drives::mac1981 {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559,"IEEE binary32 required");
namespace {
std::uint64_t fpcr()noexcept{std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
bool supported(std::uint64_t x)noexcept{return x==0||x==(std::uint64_t{1}<<24);}
float fused(float a,float b,float c)noexcept{
    float result;asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(result):"w"(a),"w"(b),"w"(c));return result;
}
struct Span{std::uintptr_t begin=0,end=0;bool valid=false;};
Span span(const void* p,std::size_t n)noexcept{
    const auto begin=reinterpret_cast<std::uintptr_t>(p);
    if(!p||n>std::numeric_limits<std::uintptr_t>::max()-begin)return {};
    return {begin,begin+n,true};
}
template<class T>Span span(const T& x)noexcept{return span(&x,sizeof(x));}
bool overlap(Span a,Span b)noexcept{return a.begin<b.end&&b.begin<a.end;}
bool independent(std::initializer_list<Span> reads,std::initializer_list<Span> writes)noexcept{
    for(auto r:reads)if(!r.valid)return false;
    for(auto a=writes.begin();a!=writes.end();++a){
        if(!a->valid||(a->begin&3u))return false;
        for(auto b=a+1;b!=writes.end();++b)if(overlap(*a,*b))return false;
        for(auto r:reads)if(overlap(*a,r))return false;
    }
    return true;
}
template<std::size_t N>bool finite(const std::array<float,N>& a)noexcept{
    for(float v:a)if(!std::isfinite(v))return false;return true;
}
bool finite(float32x4_t a)noexcept{
    float lanes[4];vst1q_f32(lanes,a);for(float v:lanes)if(!std::isfinite(v))return false;return true;
}
} // namespace
bool supportsCurrentFpEnvironment()noexcept{return supported(fpcr());}
bool conditionFeatures(const std::array<float,2>& in,const ConditionerWeightsView& w,
                       float* features,float* scratch,const ConditionerActivationProvider& p)noexcept{
    const auto mode=fpcr();
    if(!supported(mode)||!p.evaluate
       ||!independent({span(in),span(w.dense),span(w.bias),span(w),span(p)},
                      {span(features,16*sizeof(float)),span(scratch,32*sizeof(float))})
       ||!finite(in)||!finite(w.dense)||!finite(w.bias))return false;
    for(unsigned layer=0;layer<3;++layer){
        const unsigned count=layer?16u:2u,base=layer==0?0u:(layer==1?32u:288u);
        for(unsigned out=0;out<16;++out){
            float acc=w.bias[layer*16+out];
            for(unsigned i=0;i<count;++i){
                acc=fused(layer?scratch[i]:in[i],w.dense[base+out*count+i],acc);
                if(!std::isfinite(acc))return false;
            }
            scratch[16+out]=acc;
        }
        for(unsigned out=0;out<16;++out){
            float value=std::numeric_limits<float>::quiet_NaN();
            const bool ok=p.evaluate(p.context,scratch[16+out],value);
            if(fpcr()!=mode||!ok||!std::isfinite(value))return false;
            scratch[out]=value;
        }
    }
    for(unsigned out=0;out<16;++out)features[out]=scratch[out];
    return true;
}
bool projectTargets(const std::array<float,16>& features,const ProjectionWeightsView& w,
                    const ProjectionTargetsView& targets)noexcept{
    if(!supported(fpcr())
       ||!independent({span(features),span(w.scaleMatrix),span(w.offsetMatrix),span(w.scaleBias),span(w.offsetBias),span(w),span(targets)},
                      {span(targets.scale),span(targets.bias)})
       ||!finite(features)||!finite(w.scaleMatrix)||!finite(w.offsetMatrix)
       ||!finite(w.scaleBias)||!finite(w.offsetBias))return false;
    // Two complete typed576-byte copies, in the retained order. No old targets.
    targets.scale=w.scaleBias;targets.bias=w.offsetBias;
    for(unsigned layer=0;layer<3;++layer)for(unsigned feature=0;feature<16;++feature){
        const auto input=vdupq_n_f32(features[feature]);
        for(unsigned out=0;out<48;out+=4){
            const unsigned j=layer*48+out,k=layer*768+feature*48+out;
            const auto scale=vfmaq_f32(vld1q_f32(targets.scale.data()+j),input,vld1q_f32(w.scaleMatrix.data()+k));
            const auto bias=vfmaq_f32(vld1q_f32(targets.bias.data()+j),input,vld1q_f32(w.offsetMatrix.data()+k));
            // OWN guard outside Source's finite successful domain; earlier
            // groups remain, neither member of a failed group-pair is stored.
            if(!finite(scale)||!finite(bias))return false;
            vst1q_f32(targets.scale.data()+j,scale);vst1q_f32(targets.bias.data()+j,bias);
        }
    }
    return true;
}
} // namespace reloaded::dsp::drives::mac1981
