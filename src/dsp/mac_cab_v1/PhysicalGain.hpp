#pragma once
#include "Arithmetic.hpp"
#include "dsp/amps/mac/RecoveredMacMonoGain.hpp"
#include "dsp/amps/mac/RecoveredMacStereoGain.hpp"

namespace reloaded::dsp::experimental::mac_cab_v1 {
// OWN semantic fields. Aggregate defaults are not a claim about Source cold
// state; the composing owner must provide a qualified prepare descriptor.
struct PhysicalGain {GainTiming timing; GainState value;};
enum class TargetResult {unchanged,scheduled,unsupported};

// Selected-CF CAB setter order, unlike the PE scheduler: (Fs * .001) * ms.
// Atomic for this small setter only. Does not snap current to the target.
inline TargetResult scheduleTarget(PhysicalGain& gain,float target) noexcept {
    if(!finite(target)||!finite(gain.value.target))return TargetResult::unsupported;
    if(!(std::fabs(sub(gain.value.target,target))>gainEpsilon))
        return TargetResult::unchanged;
    const auto& t=gain.timing;
    if(!finite(t.sampleRate)||!(t.sampleRate>0.f)
       ||!finite(t.smoothingMilliseconds)||t.smoothingMilliseconds<0.f)
        return TargetResult::unsupported;
    const float duration=mul(mul(t.sampleRate,fromBits(0x3a83126fu)),t.smoothingMilliseconds);
    if(!finite(duration))return TargetResult::unsupported;
    const float whole=std::floor(duration);
    const float remainder=std::fmod(whole,32.f);
    const float chosen=remainder<16.f?whole:add(whole,32.f);
    const float count=std::round(sub(chosen,remainder));
    if(!finite(count))return TargetResult::unsupported;
    gain.value.target=target; gain.value.remainingSamples=count;
    return TargetResult::scheduled;
}
// Preconditions: accessible disjoint finite32-float spans and gain state;
// finite results, RN FP environment. No allocation, validation or rollback.
// v87 PHYSICAL_GAIN_CONTRACT_REVIEW qualifies the reused current-CF graph.
inline void mono32(float* values,PhysicalGain& gain) noexcept {
    amps::mac::processMonoGainBlock32(values,gain.value);
}
inline void stereo32(float* left,float* right,PhysicalGain& gain) noexcept {
    amps::mac::processStereoGainBlock32(left,right,gain.value);
}
inline void render32(float* coefficients,PhysicalGain& gain) noexcept {
    // The channel's inline envelope STORES these coefficients; multiplying a
    // ones buffer would add a different instruction, observable with FZ and
    // subnormal current. Keep this distinct from the audio-multiply kernels.
    auto& s=gain.value;
    if(std::fabs(sub(s.target,s.current))>gainEpsilon&&s.remainingSamples>0.f) {
        const float delta=div(mul(sub(s.target,s.current),32.f),s.remainingSamples);
        const float endpoint=add(s.current,delta);
        coefficients[0]=s.current;
        for(unsigned i=1;i<blockSize;++i)
            coefficients[i]=std::fma(delta,.03125f,coefficients[i-1]);
        s.remainingSamples=maxZero(sub(s.remainingSamples,32.f)); s.current=endpoint;
    } else {
        s.current=s.target;s.remainingSamples=0.f;
        for(unsigned i=0;i<blockSize;++i)coefficients[i]=s.target;
    }
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
