#include "RecoveredLatePrimitives.hpp"
#include <cmath>

namespace reloaded::dsp::timefx::late {
void readLateRingBlock32(float* output,const LateRing& ring,std::uint32_t delay) noexcept {
    auto read=(ring.writeIndex-delay+ring.size)%ring.size;
    for(unsigned i=0;i<32;++i){output[i]=ring.samples[read];read=(read+1)%ring.size;}
}
void writeLateRingBlock32(LateRing& ring,const float* input) noexcept {
    auto write=ring.writeIndex;
    for(unsigned i=0;i<32;++i){ring.samples[write]=input[i];write=(write+1)%ring.size;}
    ring.writeIndex=write;
}
void readModulatedLateRingBlock32(float* output,const LateRing& ring,
    std::int32_t delay,float previous,float next) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const auto base=static_cast<std::int32_t>(ring.writeIndex)-delay+static_cast<std::int32_t>(ring.size);
    const auto size=static_cast<std::int32_t>(ring.size);
    const float increment=(next-previous)*.03125f;
    float modulation=previous;
    for(std::int32_t i=0;i<32;++i){
        const float integral=std::floor(modulation);
        const float fraction=modulation-integral;
        const auto index=base+i-static_cast<std::int32_t>(integral);
        output[i]=(1.0f-fraction)*ring.samples[(index+1)%size]+fraction*ring.samples[index%size];
        modulation=modulation+increment;
    }
}
void processLateFilterBlock32(float* audio,LateFilter& f) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const auto& c=f.coefficients;
    for(unsigned i=0;i<32;++i){
        const float x=audio[i];
        const float y=x*c[0]+f.history[0];
        f.history[0]=(x*c[1]-y*c[3])+f.history[1];
        f.history[1]=x*c[2]-y*c[4];
        audio[i]=y;
    }
}
} // namespace reloaded::dsp::timefx::late
