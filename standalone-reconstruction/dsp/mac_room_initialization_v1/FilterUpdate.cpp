#include "FilterUpdate.hpp"
#include "../mac_cab_v1/Arithmetic.hpp"
#include <math.h>

#if !defined(__aarch64__)
#error "The selected-CF filter update requires ARM64."
#endif
namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
std::uint32_t signedRoundAwayBits(float value) noexcept {
    std::uint32_t result;
    asm volatile("fcvtas %w0, %s1":"=r"(result):"w"(value));
    return result;
}
float maximumNumber(float left,float right) noexcept {
    float value;
    asm volatile("fmaxnm %s0, %s1, %s2":"=w"(value):"w"(left),"w"(right));
    return value;
}
float roundDown(float value) noexcept {
    float result;asm volatile("frintm %s0, %s1":"=w"(result):"w"(value));
    return result;
}
float roundAway(float value) noexcept {
    float result;asm volatile("frinta %s0, %s1":"=w"(result):"w"(value));
    return result;
}
bool storage(const FilterUpdateState& s,const filter_prepare::FilterDispatch& table,
             const FilterUpdateMath& math) noexcept {
    ar::AddressSpan spans[5];
    if(!ar::addressSpan(&s,sizeof(s),spans[0])
       ||!ar::addressSpan(&s.pair,sizeof(s.pair),spans[1])
       ||!ar::addressSpan(&s.pair.network,sizeof(s.pair.network),spans[2])
       ||!ar::addressSpan(&table,sizeof(table),spans[3])
       ||!ar::addressSpan(&math,sizeof(math),spans[4]))return false;
    for(unsigned i=0;i<5;++i)for(unsigned j=0;j<i;++j)
        if(ar::overlap(spans[i],spans[j]))return false;
    // Only context points are checkable here; their whole owned extents must
    // also be disjoint under the public provider precondition.
    for(void* context:{math.context,math.coefficients.context})if(context) {
        ar::AddressSpan point;
        if(!ar::addressSpan(context,1,point))return false;
        for(const auto span:spans)if(ar::overlap(span,point))return false;
    }
    return true;
}
float target(const FilterUpdateState& s,unsigned index) noexcept {
    return index<4?s.targets0123[index]:s.pair.gainDb;
}
bool exponential(const FilterUpdateMath& math,float input,float& value) noexcept {
    const float exponent=ar::mul(input,ar::fromBits(0x3d4ccccdu));
    return ar::finite(exponent)&&math.exponential10
        &&math.exponential10(math.context,exponent,value)&&ar::finite(value);
}
bool outputGainCallback(FilterUpdateState& s,float input,
                        const FilterUpdateMath& math) noexcept {
    // Actual16f4058: target store precedes timing loads and the fmodf call.
    // PhysicalGain::scheduleTarget is deliberately not used: it commits its
    // target after all arithmetic, a different observable failure prefix.
    float gain;
    if(!exponential(math,input,gain))return false;
    auto& clock=s.pair.network.outputGain;
    if(!ar::finite(clock.value.target))return false;
    const float difference=ar::sub(clock.value.target,gain);
    if(!ar::finite(difference))return false;
    if(!(std::fabs(difference)>ar::gainEpsilon))return true;
    clock.value.target=gain;
    const float fs=clock.timing.sampleRate;
    const float ms=clock.timing.smoothingMilliseconds;
    if(!ar::finite(fs)||!ar::finite(ms))return false;
    const float scaled=ar::mul(fs,ar::fromBits(0x3a83126fu));
    const float duration=ar::mul(scaled,ms);
    if(!ar::finite(scaled)||!ar::finite(duration))return false;
    const float whole=roundDown(duration);
    float remainder;
    if(!math.remainder32||!math.remainder32(math.context,whole,remainder)
       ||!ar::finite(remainder))return false;
    const float next=ar::add(whole,32.f); // Executed before FCSEL in Source.
    const float chosen=remainder<16.f?whole:next;
    const float count=roundAway(ar::sub(chosen,remainder));
    if(!ar::finite(next)||!ar::finite(count))return false;
    clock.value.remainingSamples=count;
    return true;
}
bool callback(FilterUpdateState& s,unsigned index,float value,
              const FilterUpdateMath& math) noexcept {
    if(!ar::finite(value))return false;
    // These are the five actual constructor-bound entries, not enum labels
    // inferred from a slot ordinal. All share this semantic owner as context.
    switch(index) {
    case 0: //16f3fd0..3fe0, including saturating FCVTAS result bits.
        s.core.mode=signedRoundAwayBits(value);s.core.dirty=1;return true;
    case 1: { //16f3fe4..401c -> static1ed3b30 ___exp10f.
        float gain;if(!exponential(math,value,gain))return false;
        s.core.amplitude=gain;s.core.dirty=1;return true;
    }
    case 2: //16f4020..4034, independently rooted RET before4038.
        s.core.frequency=maximumNumber(value,1.f);s.core.dirty=1;return true;
    case 3: //16f4038..4054, an actual interior root of metadata's interval.
        s.core.quality=maximumNumber(value,ar::fromBits(0x3a83126fu));
        s.core.dirty=1;return true;
    case 4:return outputGainCallback(s,value,math);
    default:return false;
    }
}
bool updateSection(FilterUpdateState& s,unsigned index,
                   const filter_prepare::FilterDispatch& table,
                   const FilterUpdateMath& math) noexcept {
    auto& p=s.pair.parameters[index];
    // Actual169e8d4..8e0 stores parameters and fixes postscale1 even for
    // unsigned mode>9. The following254-word graph is169e220 relocated69c,
    // except these prefix stores and its separately observed byte table.
    p.frequency=s.core.frequency;p.quality=s.core.quality;
    p.amplitude=s.core.amplitude;p.mode=s.core.mode;
    s.pair.network.postScale[index]=1.f;
    filter_prepare::FilterSection section{
        p.sampleRate,p.frequency,p.quality,p.amplitude,1.f,p.mode,
        s.pair.network.coefficients[index],
        {s.pair.network.z[index][0],s.pair.network.z[index][1],
         s.pair.extraHistory[index][0],s.pair.extraHistory[index][1]}};
    const auto result=filter_prepare::calculateSection(
        section,p.mode,p.frequency,p.quality,p.amplitude,1.f,table,math.coefficients);
    if(result==filter_prepare::FilterResult::unsupported)return false;
    if(result==filter_prepare::FilterResult::updated)
        s.pair.network.coefficients[index]=section.coefficients;
    // No store to any z/extraHistory/current clock in169e8bc, including the
    // unsigned out-of-range mode path. Temporary section is not a new owner.
    return true;
}
}
bool updateFilterPair(FilterUpdateState& s,std::uint32_t force,
                      const filter_prepare::FilterDispatch& table,
                      const FilterUpdateMath& math) noexcept {
    if(!storage(s,table,math))return false;
    const bool forced=(force&1u)!=0;
    for(unsigned index=0;index<5;++index) {
        auto& c=s.controls[index];
        if(!c.callbackPresent||(!forced&&!c.dirty))continue;
        float value;
        if(forced||c.mode!=0||c.remaining==0) {
            value=target(s,index);c.current=value;c.dirty=0;c.remaining=0;
        } else {
            value=ar::add(c.current,c.increment);c.current=value;
            --c.remaining; // Deliberately retain dirty when this becomes0.
        }
        // Source stores the current/count/dirty prefix before each callback.
        // Known callbacks0..3 can set the common cache flag; callback4 cannot.
        if(!callback(s,index,value,math))return false;
    }
    if(s.core.dirty) {
        if(!updateSection(s,0,table,math))return false;
        // Actual16e9c44..50 reloads cache arguments after first normal return.
        if(!updateSection(s,1,table,math))return false;
        s.core.dirty=0;
    }
    return true;
}
bool systemUpdateExponential10(void*,float exponent,float& value) noexcept {
    if(!ar::finite(exponent))return false;
    const float result=::__exp10f(exponent);
    if(!ar::finite(result))return false;
    value=result;return true;
}
bool systemUpdateRemainder32(void*,float whole,float& value) noexcept {
    if(!ar::finite(whole))return false;
    const float result=::fmodf(whole,32.f);
    if(!ar::finite(result))return false;
    value=result;return true;
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
