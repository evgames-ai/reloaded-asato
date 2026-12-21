#include "FDNPrepare.hpp"
#include "../mac_cab_v1/Arithmetic.hpp"
#include <cmath>
#include <cstring>
#include <math.h>

#if !defined(__aarch64__)
#error "The selected-CF FDN preparation owner requires an ARM64 target."
#endif

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace room=::reloaded::dsp::experimental::mac_room_v1;
static_assert(sizeof(float)==4&&sizeof(std::int32_t)==4);
static_assert(room::roomTaps==8&&room::helperRingSize==16384
              &&room::roomLargeRingSize==262144&&room::roomModulatedRingSize==16384);

bool storage(const FDNPrepareState& s) noexcept {
    std::array<ar::AddressSpan,4> spans;
    if(!ar::addressSpan(&s,sizeof(s),spans[0])
       ||!ar::addressSpan(&s.network,sizeof(s.network),spans[1])
       ||!ar::addressSpan(&s.predelay,sizeof(s.predelay),spans[2])
       ||!ar::addressSpan(&s.early,sizeof(s.early),spans[3]))return false;
    for(unsigned i=0;i<spans.size();++i)
        for(unsigned j=0;j<i;++j)if(ar::overlap(spans[i],spans[j]))return false;
    return true;
}

// These are the three actual A64 operations, not extra inferred imports.
// In particular FSQRT retains the inherited FPCR behavior of the instruction.
float sqrt32(float value) noexcept {
    float out;asm volatile("fsqrt %s0, %s1":"=w"(out):"w"(value));return out;
}
float floor32(float value) noexcept {
    float out;asm volatile("frintm %s0, %s1":"=w"(out):"w"(value));return out;
}
float roundAway32(float value) noexcept {
    float out;asm volatile("frinta %s0, %s1":"=w"(out):"w"(value));return out;
}

// First common prefix of BOTH separately anchored coefficient entries.
bool coefficientPrefix(FDNPrepareState& s,float value,float gainParameter,
                       float& base,float& fs,float& angleScale) noexcept {
    if(!ar::finite(value)||!ar::finite(gainParameter)||!ar::finite(s.sampleRate))return false;
    const float scaled=ar::mul(gainParameter,ar::fromBits(0x3d4ccccdu));
    const float exponent=ar::div(scaled,s.sampleRate);
    if(!ar::finite(scaled)||!ar::finite(exponent))return false;
    base=::__exp10f(exponent); // actual1ed3b30, current ___exp10f join.
    if(!ar::finite(base))return false;
    fs=s.sampleRate; // actual fresh load after the math call.
    angleScale=ar::mul(value,ar::fromBits(0x40490fdbu));
    return ar::finite(fs)&&ar::finite(angleScale);
}

bool coefficientStage(FDNPrepareState& s,unsigned j,float base,float fs,float angleScale,
                      float& g,float& t,float& h) noexcept {
    const float delay=s.delayMilliseconds[j];
    if(!ar::finite(delay))return false;
    const float ms=ar::mul(delay,ar::fromBits(0x3a83126fu));
    const float exponent=ar::mul(ms,fs);
    if(!ar::finite(ms)||!ar::finite(exponent))return false;
    g=::powf(base,exponent); // actual1ed4148, current _powf join.
    if(!ar::finite(g))return false;
    // This load follows powf, matching the actual Source operand order.
    const float scale=s.network.damping[j].sampleRate;
    if(!ar::finite(scale))return false;
    const float angle=ar::mul(angleScale,scale);
    if(!ar::finite(angle))return false;
    t=::tanf(angle); // actual1ed44e4, current _tanf join.
    if(!ar::finite(t))return false;
    h=sqrt32(g);
    return ar::finite(h);
}

bool timingCount(const room::PhysicalGain& gain,float& count) noexcept {
    // Target is already stored by the caller. These timing values are fresh;
    // no positive-Fs/ms clamp or generic scheduler policy is inserted.
    const auto& timing=gain.timing;
    if(!ar::finite(timing.sampleRate)||!ar::finite(timing.smoothingMilliseconds))return false;
    const float msFactor=ar::mul(timing.sampleRate,ar::fromBits(0x3a83126fu));
    const float duration=ar::mul(msFactor,timing.smoothingMilliseconds);
    if(!ar::finite(msFactor)||!ar::finite(duration))return false;
    const float n=floor32(duration);
    const float r=::fmodf(n,32.f); // actual1ed3d28, current _fmodf join.
    if(!ar::finite(n)||!ar::finite(r))return false;
    const float plus=ar::add(n,32.f); // evaluated before FCSEL in Source.
    const float selected=r<16.f?n:plus; // finite admitted domain of FCSEL LT.
    const float difference=ar::sub(selected,r);
    if(!ar::finite(plus)||!ar::finite(difference))return false;
    count=roundAway32(difference);
    return ar::finite(count);
}

void snapCached(room::PhysicalGain& gain,float seed) noexcept {
    float chosen=gain.value.target;
    if(std::fabs(ar::sub(chosen,seed))>ar::gainEpsilon) {
        gain.value.target=seed;chosen=seed;
    }
    gain.value.current=chosen;
}
} // namespace

bool prepareFirstGroup(FDNPrepareState& s,float value,float gainParameter) noexcept {
    if(!storage(s))return false;
    float base,fs,angleScale;
    if(!coefficientPrefix(s,value,gainParameter,base,fs,angleScale))return false;
    for(unsigned j=0;j<8;++j) {
        float g,t,h;
        if(!coefficientStage(s,j,base,fs,angleScale,g,t,h))return false;
        const float denominator=ar::add(h,t);
        const float inverse=ar::div(1.f,denominator);
        const float difference=ar::sub(t,h);
        const float a=ar::mul(inverse,difference);
        const float bNumerator=std::fma(t,g,h);
        const float b=ar::mul(inverse,bNumerator);
        // A64 FNMSUB(t,g,h) = fused(t*g-h), not h-t*g.
        const float cNumerator=std::fma(t,g,-h);
        const float c=ar::mul(inverse,cNumerator);
        if(!ar::finite(denominator)||!ar::finite(inverse)||!ar::finite(difference)
           ||!ar::finite(a)||!ar::finite(bNumerator)||!ar::finite(b)
           ||!ar::finite(cNumerator)||!ar::finite(c))return false;
        auto& damping=s.network.damping[j];
        damping.firstA1=a;damping.firstB0=b;damping.firstB1=c;
    }
    return true;
}

bool prepareSecondGroup(FDNPrepareState& s,float value,float gainParameter) noexcept {
    if(!storage(s))return false;
    float base,fs,angleScale;
    if(!coefficientPrefix(s,value,gainParameter,base,fs,angleScale))return false;
    for(unsigned j=0;j<8;++j) {
        float g,t,h;
        if(!coefficientStage(s,j,base,fs,angleScale,g,t,h))return false;
        const float product=ar::mul(h,t); // actual separately rounded177fff0.
        const float denominator=std::fma(h,t,1.f);
        const float inverse=ar::div(1.f,denominator);
        const float a=std::fma(product,inverse,-inverse); // do NOT factor.
        const float bNumerator=std::fma(h,t,g);
        const float b=ar::mul(inverse,bNumerator);
        const float cNumerator=std::fma(h,t,-g);
        const float c=ar::mul(inverse,cNumerator);
        if(!ar::finite(product)||!ar::finite(denominator)||!ar::finite(inverse)
           ||!ar::finite(a)||!ar::finite(bNumerator)||!ar::finite(b)
           ||!ar::finite(cNumerator)||!ar::finite(c))return false;
        auto& damping=s.network.damping[j];
        damping.secondA1=a;damping.secondB0=b;damping.secondB1=c;
    }
    return true;
}

bool prepareDecay(FDNPrepareState& s,float value) noexcept {
    if(!storage(s)||!ar::finite(value))return false;
    s.decayParameter=value; //1780288 precedes the inhibit load/branch.
    if(s.decayInhibit)return true;
    if(!ar::finite(s.sampleRate))return false;
    const float product=ar::mul(s.sampleRate,value);
    const float exponent=ar::div(-3.f,product);
    if(!ar::finite(product)||!ar::finite(exponent))return false;
    const float base=::__exp10f(exponent);
    if(!ar::finite(base))return false;
    const float fs=s.sampleRate; // actual17802bc reload.
    if(!ar::finite(fs))return false;
    for(unsigned j=0;j<8;++j) {
        if(!ar::finite(s.delayMilliseconds[j]))return false;
        const float ms=ar::mul(s.delayMilliseconds[j],ar::fromBits(0x3a83126fu));
        const float power=ar::mul(ms,fs);
        if(!ar::finite(ms)||!ar::finite(power))return false;
        const float g=::powf(base,power);
        if(!ar::finite(g))return false;
        s.gainCache[j]=g; // always before epsilon, even when target is retained.
        auto& gain=s.network.decay[j];
        if(!ar::finite(gain.value.target))return false;
        const float difference=ar::sub(gain.value.target,g);
        if(!ar::finite(difference))return false;
        if(!(std::fabs(difference)>ar::gainEpsilon))continue;
        gain.value.target=g; // precedes fresh timing read, even on later false.
        float count;
        if(!timingCount(gain,count))return false;
        gain.value.remainingSamples=count;
    }
    return true;
}

bool forceDecay(FDNPrepareState& s,float value) noexcept {
    if(!storage(s)||!ar::finite(value))return false;
    s.decayInhibit=0;
    s.network.dampingBlend=0.f; // H+14=D+168, WZR32 at1775450; not a counter.
    return prepareDecay(s,value);
}

bool resetFDN(FDNPrepareState& s) noexcept {
    if(!storage(s))return false;
    // Preflight ONLY the values used by the later snap. Poisoned history and
    // old current/count are safe to clear; unused descriptors are not read.
    for(unsigned j=0;j<8;++j)
        if(!ar::finite(s.gainCache[j])||!ar::finite(s.network.decay[j].value.target)
           ||!ar::finite(ar::sub(s.network.decay[j].value.target,s.gainCache[j])))return false;

    // Ten actual clears1780758..17807ec, with only their observed footprints.
    std::memset(s.predelay.history.data(),0,s.predelay.history.size()*sizeof(float));
    for(auto& diffuser:s.network.diffusers)
        std::memset(diffuser.ring.data(),0,diffuser.ring.size()*sizeof(float));
    std::memset(s.early.history[0].data(),0,s.early.history[0].size()*sizeof(float));
    std::memset(s.early.history[1].data(),0,s.early.history[1].size()*sizeof(float));
    std::memset(s.network.largeRing.data(),0,s.network.largeRing.size()*sizeof(float));
    for(auto& delay:s.network.modulated) {
        // Source P+c,65540B starts AT the32-bit write head, then16384floats;
        // it is not a16385-float ring or an extra tail sentinel.
        delay.writeIndex=0;std::memset(delay.ring.data(),0,delay.ring.size()*sizeof(float));
    }
    for(unsigned j=0;j<8;++j) {
        auto& d=s.network.damping[j];
        d.previousIntermediate=0.f;
        if(j<7){d.previousInput=0.f;d.previousOutput=0.f;}
    }
    // The last8B history clear is delayed past the first literalFs store in
    // the actual body; no intervening unknown call or alias is introduced.
    const float firstSeed=s.gainCache[0];
    s.network.decay[0].timing.sampleRate=ar::fromBits(0x473b8000u);
    s.network.damping[7].previousInput=0.f;s.network.damping[7].previousOutput=0.f;
    snapCached(s.network.decay[0],firstSeed);
    for(unsigned j=1;j<8;++j) {
        const float seed=s.gainCache[j];
        // Source8B VA4f1c0a0={00000000,473b8000}: previous remaining+nextFs.
        s.network.decay[j-1].value.remainingSamples=0.f;
        s.network.decay[j].timing.sampleRate=ar::fromBits(0x473b8000u);
        snapCached(s.network.decay[j],seed);
    }
    s.network.decay[7].value.remainingSamples=0.f;
    return true;
}
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
