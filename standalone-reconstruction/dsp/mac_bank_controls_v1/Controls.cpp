#include "Controls.hpp"
#include <math.h>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected bank callback projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_bank_controls_v1 {
namespace {
float floor32(float value) noexcept {
    float out;asm volatile("frintm %s0, %s1":"=w"(out):"w"(value));return out;
}
float round32(float value) noexcept {
    float out;asm volatile("frinta %s0, %s1":"=w"(out):"w"(value));return out;
}
float unsigned32(std::uint32_t value) noexcept {
    float out;asm volatile("ucvtf %s0, %w1":"=w"(out):"r"(value));return out;
}
float fusedDifference(float a,float b,float oldTarget) noexcept {
    // Keep the actual A64 instruction rather than a rounded FMUL+FSUB.
    float out;
    asm volatile("fmsub %s0, %s1, %s2, %s3"
                 :"=w"(out):"w"(a),"w"(b),"w"(oldTarget));
    return out;
}
void rawStore(float& destination,float value) noexcept {
    std::memcpy(&destination,&value,sizeof(value));
}

// Caller already stored target, as in177c2f0/177c564 and each pan arm.
bool countAfterTarget(cab::PhysicalGain& gain) noexcept {
    const float fs=gain.timing.sampleRate;
    const float ms=gain.timing.smoothingMilliseconds;
    if(!cab::finite(fs)||!cab::finite(ms))return false;
    const float scaled=cab::mul(fs,cab::fromBits(0x3a83126fu));
    if(!cab::finite(scaled))return false;
    const float duration=cab::mul(scaled,ms);
    if(!cab::finite(duration))return false;
    const float whole=floor32(duration);
    const float remainder=::fmodf(whole,32.f);
    if(!cab::finite(remainder))return false;
    // Source evaluates FADD even when FCSEL subsequently chooses whole.
    const float plus=cab::add(whole,32.f);
    if(!cab::finite(plus))return false;
    const float difference=cab::sub(remainder<16.f?whole:plus,remainder);
    if(!cab::finite(difference))return false;
    const float count=round32(difference);
    if(!cab::finite(count))return false;
    gain.value.remainingSamples=count;
    return true;
}
bool storeTarget(cab::PhysicalGain& gain,float target) noexcept {
    rawStore(gain.value.target,target);
    return cab::finite(target)&&countAfterTarget(gain);
}

bool childRecord(cab::ScalarRecord& record,float value) noexcept {
    const float oldRequested=record.requested;
    if(!cab::finite(oldRequested)||!cab::finite(value))return false;
    const bool changed=oldRequested!=value;
    const bool dirty=record.dirty||changed;
    const std::uint32_t n=record.transitionSamples; // L30, not L34.
    record.dirty=dirty;
    if(dirty&&n!=0&&record.mode==0)record.remaining=n;
    rawStore(record.requested,value);
    const float current=record.current;
    if(!cab::finite(current))return false;
    const float denominator=n?unsigned32(n):1.f;
    const float difference=cab::sub(value,current);
    if(!cab::finite(difference))return false;
    const float increment=cab::div(difference,denominator);
    if(!cab::finite(increment))return false;
    record.increment=increment;
    return true;
}
bool fanout(const BankControlState& state,float value,unsigned index) noexcept {
    return childRecord(state.prework.first.controls[index],value)
        &&childRecord(state.prework.second.controls[index],value);
}
bool sharedProduct(const BankControlState& state,float a,float b) noexcept {
    auto& gain=state.bank.sharedLevelPhase;
    const float oldTarget=gain.value.target;
    if(!cab::finite(a)||!cab::finite(b)||!cab::finite(oldTarget))return false;
    const float difference=fusedDifference(a,b,oldTarget);
    if(!cab::finite(difference))return false;
    if(!(::fabsf(difference)>cab::gainEpsilon))return true;
    return storeTarget(gain,cab::mul(a,b));
}

bool panTarget(cab::PhysicalGain& gain,float target) noexcept {
    const float oldTarget=gain.value.target;
    if(!cab::finite(oldTarget)||!cab::finite(target))return false;
    // Literal0 uses FABS; literal1/halfpower use FADD(-constant); the
    // polynomial uses FABD. All have this finite RN absolute difference.
    const float difference=target==0.f?oldTarget:cab::sub(oldTarget,target);
    if(!cab::finite(difference))return false;
    if(!(::fabsf(difference)>cab::gainEpsilon))return true;
    return storeTarget(gain,target);
}
bool panTargets(const BankControlState& state) noexcept {
    auto& bank=state.bank;
    if(state.stereoActive!=0) {
        const float halfPower=cab::fromBits(0x3f353bf3u);
        return panTarget(bank.panLeft,halfPower)
            &&panTarget(bank.panRight,halfPower)
            &&panTarget(bank.preRight,1.f)&&panTarget(bank.merge,0.f);
    }
    //17782b8..1778398: do these BEFORE the cached-pan load/arithmetic.
    if(!panTarget(bank.preRight,0.f)||!panTarget(bank.merge,1.f))return false;
    const float p=state.cachedPan;
    if(!cab::finite(p))return false;
    const float t=cab::mul(p,.5f);
    if(!cab::finite(t))return false;
    const std::array<float,2> q{cab::sub(.5f,t),cab::add(t,.5f)};
    std::array<float,2> gains;
    for(unsigned i=0;i<2;++i) {
        if(!cab::finite(q[i]))return false;
        const float square=cab::mul(q[i],q[i]);
        if(!cab::finite(square))return false;
        const float quadratic=cab::mul(square,cab::fromBits(0xbf54efbdu));
        if(!cab::finite(quadratic))return false;
        gains[i]=std::fma(cab::fromBits(0x3fea77deu),q[i],quadratic);
        if(!cab::finite(gains[i]))return false;
    }
    //17783e0 STRD precedes BOTH old-target comparisons and timing calls.
    std::memcpy(bank.cachedPanGains.data(),gains.data(),2*sizeof(float));
    return panTarget(bank.panLeft,gains[0])&&panTarget(bank.panRight,gains[1]);
}

struct Admission {
    std::array<cab::AddressSpan,18> spans;
    unsigned size=0;
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        cab::AddressSpan span;
        if(size==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u))
           ||!cab::addressSpan(pointer,bytes,span))return false;
        for(unsigned i=0;i<size;++i)if(cab::overlap(span,spans[i]))return false;
        spans[size++]=span;return true;
    }
    template<class T>bool object(const T& value) noexcept {
        return add(&value,sizeof(value),alignof(T));
    }
};
} // namespace

bool microphone(const BankControlState& state,float value) noexcept {return fanout(state,value,0);}
bool distance(const BankControlState& state,float value) noexcept {return fanout(state,value,1);}
bool position(const BankControlState& state,float value) noexcept {return fanout(state,value,2);}

bool affine(const BankControlState& state,float value) noexcept {
    if(!cab::finite(value))return false;
    const float exponent=std::fma(value,cab::fromBits(0x3d4ccccdu),
                                cab::fromBits(0xbe99999au));
    if(!cab::finite(exponent))return false;
    const float amplitude=::__exp10f(exponent);
    rawStore(state.amplitude,amplitude); //177c2c4, BEFORE cache/target loads.
    const float polarity=state.polarity;
    return sharedProduct(state,polarity,amplitude);
}
bool phase(const BankControlState& state,float value) noexcept {
    if(!cab::finite(value))return false;
    const float polarity=round32(value)>0.f?-1.f:1.f;
    rawStore(state.polarity,polarity); //177c534, BEFORE amplitude/target loads.
    const float amplitude=state.amplitude;
    return sharedProduct(state,amplitude,polarity);
}
bool pan(const BankControlState& state,float value) noexcept {
    rawStore(state.cachedPan,value); //177c350: raw first store, even if unused.
    return panTargets(state);
}
bool stereo(const BankControlState& state,float value) noexcept {
    const std::uint8_t old=state.stereoActive; // Actual load before FRINTA.
    if(!cab::finite(value))return false;
    const std::uint8_t next=round32(value)>0.f?1u:0u;
    if(old!=next)state.stereoActive=next;
    return panTargets(state); // Even an unchanged byte takes the tail edge.
}

bool Binding::install() noexcept {
    Admission a;
    if(installed_||failed_||state_.prework.bank>=cab::bankCount
       ||!a.object(*this)||!a.object(state_.prework)
       ||!a.add(state_.prework.controls.data(),7*sizeof(cab::ScalarRecord*),
                 alignof(cab::ScalarRecord*))
       ||!a.object(state_.prework.assets)||!a.object(state_.prework.first)
       ||!a.object(state_.prework.second)||!a.object(state_.bank)
       ||!a.object(state_.cachedPan)||!a.object(state_.stereoActive)
       ||!a.object(state_.amplitude)||!a.object(state_.polarity)) {
        failed_=true;return false;
    }
    for(const auto* record:state_.prework.controls)
        if(!a.add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord))) {
            failed_=true;return false;
        }
    const std::array<void(*)(void*,float) noexcept,7> callbacks{
        mic,amp,panValue,dist,pos,polarityValue,stereoValue};
    for(unsigned i=0;i<callbacks.size();++i) {
        auto& record=*state_.prework.controls[i];
        record.callback=callbacks[i];record.context=this;record.supportProbe=support;
    }
    installed_=true;
    return true;
}
void Binding::mic(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!microphone(self.state_,value))self.failed_=true;
}
void Binding::amp(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!affine(self.state_,value))self.failed_=true;
}
void Binding::panValue(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!pan(self.state_,value))self.failed_=true;
}
void Binding::dist(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!distance(self.state_,value))self.failed_=true;
}
void Binding::pos(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!position(self.state_,value))self.failed_=true;
}
void Binding::polarityValue(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!phase(self.state_,value))self.failed_=true;
}
void Binding::stereoValue(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!stereo(self.state_,value))self.failed_=true;
}
bool Binding::support(const void* p) noexcept {
    return static_cast<const Binding*>(p)->supported();
}
} // namespace reloaded::dsp::experimental::mac_bank_controls_v1
