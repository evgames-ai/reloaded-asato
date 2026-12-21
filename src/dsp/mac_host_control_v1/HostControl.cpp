#include "HostControl.hpp"
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected host control projection requires Apple ARM64."
#endif
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif

namespace reloaded::dsp::experimental::mac_host_control_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
static_assert(sizeof(ClockRecord)==32&&sizeof(float)==4);
static_assert(std::numeric_limits<float>::is_iec559);
enum Word : unsigned {currentWord,targetWord,incrementWord,lowerWord,upperWord};

float load(const ClockRecord& r,Word i) noexcept {
    float value;std::memcpy(&value,&r.preserved[i],4);return value;
}
void store(ClockRecord& r,Word i,float value) noexcept {
    std::memcpy(&r.preserved[i],&value,4);
}
float minNumber(float a,float b) noexcept {
    float r;asm volatile("fminnm %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float maxNumber(float a,float b) noexcept {
    float r;asm volatile("fmaxnm %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
bool equal(float a,float b) noexcept {
    unsigned r;asm volatile("fcmp %s1, %s2\n\tcset %w0, eq"
        :"=r"(r):"w"(a),"w"(b):"cc");return r!=0;
}
bool positive(float a) noexcept {
    unsigned r;asm volatile("fcmp %s1, #0.0\n\tcset %w0, gt"
        :"=r"(r):"w"(a):"cc");return r!=0;
}
std::uint8_t acquireByte(const std::uint8_t& byte) noexcept {
    unsigned r;asm volatile("ldarb %w0, [%1]":"=r"(r):"r"(&byte):"memory");
    return static_cast<std::uint8_t>(r);
}
void snap(ClockRecord& r,float target) noexcept {
    // No concurrent observer/alias is admitted. This is the final bit effect
    // of the Source bulk/scalar snap paths, not their atomic-store schedule.
    const auto word=ar::bits(target);
    r.preserved[currentWord]=word;r.preserved[targetWord]=word;
    r.preserved[lowerWord]=word;r.preserved[upperWord]=word;
    r.preserved[incrementWord]=0u;
}
bool recordShape(const ClockRecord& r) noexcept {
    ar::AddressSpan span;
    return !(reinterpret_cast<std::uintptr_t>(&r)&(alignof(ClockRecord)-1u))
        &&ar::addressSpan(&r,sizeof(r),span);
}

// Ten protected regions: the two administrative views, the live Base range
// descriptors and seven actual referenced fields. This inspects no FP value.
using Protected=std::array<ar::AddressSpan,10>;
template<class T>bool objectSpan(const T& object,ar::AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(&object)&(alignof(T)-1u))
        &&ar::addressSpan(&object,sizeof(T),span);
}
bool coreShape(HostTargetState& s,const HostTargetProviders& p,Protected& a) noexcept {
    if(!objectSpan(s,a[0])||!objectSpan(p,a[1])||!objectSpan(s.ranges,a[2])
       ||!objectSpan(s.controlMode,a[3])||!objectSpan(s.flag10,a[4])
       ||!objectSpan(s.flag11,a[5])||!objectSpan(s.flag12,a[6])
       ||!objectSpan(s.mix,a[7])||!objectSpan(s.outputFactor,a[8])
       ||!objectSpan(s.savedInputFactor,a[9]))return false;
    for(unsigned i=0;i<a.size();++i)
        for(unsigned j=0;j<i;++j)if(ar::overlap(a[i],a[j]))return false;
    return true;
}
bool rangeShape(const ClockRanges& ranges,const Protected& a) noexcept {
    std::array<ar::AddressSpan,3> spans{};
    for(unsigned i=0;i<ranges.size();++i) {
        const auto r=ranges[i];
        if(r.empty())continue; // Empty data pointers are not dereferenced.
        if(r.size()>SIZE_MAX/sizeof(ClockRecord)
           ||(reinterpret_cast<std::uintptr_t>(r.data())&(alignof(ClockRecord)-1u))
           ||!ar::addressSpan(r.data(),r.size()*sizeof(ClockRecord),spans[i]))return false;
        for(const auto protectedPart:a)if(ar::overlap(spans[i],protectedPart))return false;
        for(unsigned j=0;j<i;++j)
            if(!ranges[j].empty()&&ar::overlap(spans[i],spans[j]))return false;
    }
    return true;
}
bool mapped(const HostMap& provider,float argument,float& result,HostTargetState& s) noexcept {
    result=argument;
    if(provider.invoke&&!provider.invoke(provider.context,argument,result,s))return false;
    return ar::finite(result);
}
bool outputTarget(HostTargetState& s,const HostTargetProviders& p,float& target) noexcept {
    const float argument=s.mix; // Fresh AFTER the earlier saved-input map.
    if(!ar::finite(argument))return false;
    float result;
    if(!mapped(p.output,argument,result,s))return false;
    const float factor=s.outputFactor; // Fresh AFTER this output map.
    if(!ar::finite(factor))return false;
    target=ar::mul(factor,result);
    return ar::finite(target);
}
} // namespace

bool retargetClockRecord(ClockRecord& r,float target,std::uint32_t force) noexcept {
    if(!recordShape(r)||!ar::finite(target))return false;
    if(force&1u){snap(r,target);return true;}
    const float oldTarget=load(r,targetWord);
    if(!ar::finite(oldTarget))return false;
    if(equal(oldTarget,target))return true;
    const float previousN=r.samples;
    if(!ar::finite(previousN))return false;
    const float n=maxNumber(previousN,1.f);
    r.samples=n; // BEFORE the reached current comparison/arithmetic.
    if(equal(n,1.f)){snap(r,target);return true;}
    const float current=load(r,currentWord);
    if(!ar::finite(current))return false;
    if(equal(current,target)){snap(r,target);return true;}
    const float delta=ar::sub(target,current);
    if(!ar::finite(delta))return false;
    const float increment=ar::div(delta,n);
    if(!ar::finite(increment))return false;
    store(r,incrementWord,increment);
    const bool increasing=positive(increment);
    const float upper=increasing?target:current;
    const float lower=increasing?current:target;
    store(r,targetWord,target);
    store(r,lowerWord,lower);store(r,upperWord,upper);
    const float sum=ar::add(increment,current);
    if(!ar::finite(sum))return false;
    const float bounded=minNumber(sum,upper);
    if(!ar::finite(bounded))return false;
    const float prediction=maxNumber(lower,bounded);
    if(!ar::finite(prediction))return false;
    // FCCMP(...,#0,NE): increment==0 supplies NZCV0/Z=0; no stall snap!
    if(!equal(increment,0.f)&&equal(prediction,current))snap(r,target);
    return true;
}

bool forceHostTargets(HostTargetState& s,const HostTargetProviders& p,
                      std::uint32_t force) noexcept {
    Protected protectedParts;
    if(!coreShape(s,p,protectedParts))return false;
    const std::uint8_t flag11=acquireByte(s.flag11); // ONE cached acquire.
    float savedTarget=1.f,inputTarget=1.f,wetTarget=0.f;
    if(!(flag11&1u)) {
        const float mix=s.mix;
        if(!ar::finite(mix))return false;
        const float argument=ar::sub(1.f,mix);
        if(!ar::finite(argument))return false;
        float result;
        if(!mapped(p.savedInput,argument,result,s))return false;
        const float factor=s.savedInputFactor;
        if(!ar::finite(factor))return false;
        savedTarget=ar::mul(factor,result);
        if(!ar::finite(savedTarget))return false;
    }
    const std::uint32_t mode=s.controlMode; // AFTER the saved-input callback.
    if(mode==0u) {
        inputTarget=0.f;
        if(!(flag11&1u)) {
            if(!outputTarget(s,p,wetTarget))return false;
            inputTarget=1.f;
        }
    } else if(mode==2u) {
        if(!(flag11&1u)&&!outputTarget(s,p,wetTarget))return false;
    } else if(mode==1u) {
        if(!outputTarget(s,p,wetTarget))return false;
        inputTarget=(flag11&1u)?0.f:1.f;
    }
    bool override=bool(acquireByte(s.flag10)&1u);
    if(!override)override=bool(acquireByte(s.flag12)&1u);
    if(!override) {
        if(!p.probe)return false;
        std::uint32_t result=0;
        if(!p.probe(p.probeContext,result,s))return false;
        override=result!=0u; // W0 is not a bit0 boolean.
    }
    if(override) {
        savedTarget=0.f;wetTarget=0.f;
        if(s.controlMode!=1u)inputTarget=0.f; // FRESH after the probe.
    }
    // Callbacks may have changed the actual Base views. Derivation/callbacks
    // above occur even with three empty ranges. No shadow record bank exists.
    if(!coreShape(s,p,protectedParts)||!rangeShape(s.ranges,protectedParts))return false;
    const std::array<float,3> targets{savedTarget,wetTarget,inputTarget};
    for(unsigned i=0;i<s.ranges.size();++i)
        for(ClockRecord& record:s.ranges[i])
            if(!retargetClockRecord(record,targets[i],force))return false;
    return true;
}
} // namespace reloaded::dsp::experimental::mac_host_control_v1
