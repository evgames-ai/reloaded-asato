#include "RecoveredMacProteinConditioner.hpp"
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This isolated OWN Protein conditioner requires Apple ARM64.
#endif

namespace reloaded::dsp::drives::mac {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559,
              "The OWN contract requires IEEE binary32 storage.");
namespace {
std::uint64_t fpcr() noexcept {
    std::uint64_t result;
    asm volatile("mrs %0, fpcr":"=r"(result)::"memory");
    return result;
}
bool supported(std::uint64_t value) noexcept {
    return value==0||value==(std::uint64_t{1}<<24);
}
float fused(float a,float b,float addend) noexcept {
    float result;
    // OWN arithmetic instruction, not captured Source bytes or a Source call.
    asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(result):"w"(a),"w"(b),"w"(addend));
    return result;
}
struct Span {std::uintptr_t begin=0,end=0;bool valid=false;};
Span span(const void* address,std::size_t size) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(address);
    if(!address||size>std::numeric_limits<std::uintptr_t>::max()-begin)return {};
    return {begin,begin+size,true};
}
template<class T>Span span(const T& value) noexcept {return span(&value,sizeof(value));}
bool overlap(Span a,Span b) noexcept {return a.begin<b.end&&b.begin<a.end;}
bool independent(std::initializer_list<Span> reads,Span features,Span scratch) noexcept {
    if(!features.valid||!scratch.valid||(features.begin&3u)||(scratch.begin&3u)
       ||overlap(features,scratch))return false;
    for(auto r:reads)if(!r.valid||overlap(r,features)||overlap(r,scratch))return false;
    return true;
}
template<std::size_t N>bool finite(const std::array<float,N>& values) noexcept {
    for(float value:values)if(!std::isfinite(value))return false;
    return true;
}
} // namespace

bool supportsCurrentFpEnvironment() noexcept {return supported(fpcr());}

bool conditionFeatures(const std::array<float,2>& inputs,
                       const ConditionerWeightsView& w,
                       float* features,float* scratch,
                       const ConditionerActivationProvider& activation) noexcept {
    const auto callerFp=fpcr();
    if(!supported(callerFp)||!activation.evaluate
       ||!independent({span(inputs),span(w.dense),span(w.bias),span(w),span(activation)},
                      span(features,32*sizeof(float)),span(scratch,64*sizeof(float)))
       ||!finite(inputs)||!finite(w.dense)||!finite(w.bias))return false;

    for(unsigned layer=0;layer<3;++layer) {
        const unsigned count=layer?32u:2u;
        const unsigned base=layer==0?0u:(layer==1?64u:1088u);
        for(unsigned out=0;out<32;++out) {
            float value=w.bias[layer*32+out];
            for(unsigned in=0;in<count;++in) {
                const float input=layer?scratch[in]:inputs[in];
                value=fused(input,w.dense[base+out*count+in],value);
                if(!std::isfinite(value))return false;
            }
            scratch[32+out]=value;
        }
        // Strict dense-layer barrier: provider sees the complete upper half.
        for(unsigned out=0;out<32;++out) {
            float value=std::numeric_limits<float>::quiet_NaN();
            const bool ok=activation.evaluate(activation.context,scratch[32+out],value);
            if(fpcr()!=callerFp||!ok||!std::isfinite(value))return false;
            scratch[out]=value;
        }
    }
    // Feature publication is atomic in the failure-policy sense, not an
    // inter-thread atomic store. Concurrent observers/owners are excluded.
    for(unsigned out=0;out<32;++out)features[out]=scratch[out];
    return true;
}
} // namespace reloaded::dsp::drives::mac
