#include "Controls.hpp"
#include <math.h>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected IR callback projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_ir_controls_v1 {
namespace {
float floor32(float value) noexcept {
    float out;asm volatile("frintm %s0, %s1":"=w"(out):"w"(value));return out;
}
float round32(float value) noexcept {
    float out;asm volatile("frinta %s0, %s1":"=w"(out):"w"(value));return out;
}
bool axis(cab::IRState& state,float value,bool isDistance) noexcept {
    auto& g=state.grid;
    float& target=isDistance?g.targetDistance:g.targetPosition;
    std::memcpy(&target,&value,sizeof(float)); // First Source store, raw bits.
    const float current=isDistance?g.distance:g.position;
    if(!cab::finite(value)||!cab::finite(current))return false;
    const float difference=cab::sub(value,current);
    if(!cab::finite(difference))return false;
    const float increment=cab::mul(difference,cab::fromBits(0x3d800000u));
    if(!cab::finite(increment))return false;
    (isDistance?g.distanceIncrement:g.positionIncrement)=increment;
    g.remaining=16u;
    state.dirty=true;
    return true;
}
}

bool microphone(cab::IRState& state,float value) noexcept {
    if(!cab::finite(value))return false;
    std::int32_t choice;
    asm volatile("fcvtzs %w0, %s1":"=r"(choice):"w"(value));
    if(choice>9) {
        if(choice==10) {state.custom=true;state.dirty=true;}
        return true;
    }
    state.requestedMicrophone=choice;
    state.custom=false;
    state.micSwitchPending=true;
    auto& gain=state.loaderGain;
    const float oldTarget=gain.value.target;
    if(!cab::finite(oldTarget))return false;
    if(!(::fabsf(oldTarget)>cab::gainEpsilon))return true;
    gain.value.target=0.f; // Source writes this BEFORE any scheduler loads/call.
    const float fs=gain.timing.sampleRate;
    const float ms=gain.timing.smoothingMilliseconds;
    if(!cab::finite(fs)||!cab::finite(ms))return false;
    const float scale=cab::mul(fs,cab::fromBits(0x3a83126fu));
    if(!cab::finite(scale))return false;
    const float duration=cab::mul(scale,ms);
    if(!cab::finite(duration))return false;
    const float whole=floor32(duration);
    const float remainder=::fmodf(whole,32.f);
    if(!cab::finite(remainder))return false;
    const float plus=cab::add(whole,32.f);
    if(!cab::finite(plus))return false;
    const float count=round32(cab::sub(remainder<16.f?whole:plus,remainder));
    if(!cab::finite(count))return false;
    gain.value.remainingSamples=count;
    return true;
}
bool distance(cab::IRState& state,float value) noexcept {return axis(state,value,true);}
bool position(cab::IRState& state,float value) noexcept {return axis(state,value,false);}

bool Binding::install() noexcept {
    cab::AddressSpan binding,owner;
    if(installed_||failed_||!cab::addressSpan(this,sizeof(*this),binding)
       ||!cab::addressSpan(&state_,sizeof(state_),owner)||cab::overlap(binding,owner)) {
        failed_=true;return false;
    }
    const std::array<void(*)(void*,float) noexcept,3> callbacks{mic,dist,pos};
    for(unsigned i=0;i<3;++i) {
        state_.controls[i].callback=callbacks[i];
        state_.controls[i].context=this;
        state_.controls[i].supportProbe=support;
    }
    installed_=true;
    return true;
}
void Binding::mic(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!microphone(self.state_,value))self.failed_=true;
}
void Binding::dist(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!distance(self.state_,value))self.failed_=true;
}
void Binding::pos(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!position(self.state_,value))self.failed_=true;
}
bool Binding::support(const void* p) noexcept {
    return static_cast<const Binding*>(p)->supported();
}
} // namespace reloaded::dsp::experimental::mac_ir_controls_v1
