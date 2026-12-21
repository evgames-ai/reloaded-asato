#include "ChannelPrepare.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include <math.h>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
static_assert(cab::channelBanks==3&&cab::channelRingSize==128);
static_assert(sizeof(cab::ConvolutionState::history)==8192);
static_assert(sizeof(std::array<float,cab::impulseLength>)==4096);

bool systemExp10(float exponent,float& value) noexcept {
#if defined(__APPLE__)
    value=::__exp10f(exponent);
    return cab::finite(value);
#else
    (void)exponent;(void)value;return false;
#endif
}
bool systemPower(float base,float exponent,float& value) noexcept {
#if defined(__APPLE__)
    value=::powf(base,exponent);
    return cab::finite(value);
#else
    (void)base;(void)exponent;(void)value;return false;
#endif
}

template<class T> bool objectSpan(const T* pointer,cab::AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(pointer)&(alignof(T)-1u))
        &&cab::addressSpan(pointer,sizeof(T),span);
}
bool disjoint(cab::AddressSpan span,const cab::AddressSpan* spans,
              unsigned count) noexcept {
    for(unsigned i=0;i<count;++i)if(cab::overlap(span,spans[i]))return false;
    return true;
}

// Admission of OWN object identities only; no Source layout is reproduced.
// Histories/work will be overwritten and coefficients/caches are not used.
bool structuralAdmission(const ChannelPrepareState& view,
                         const ChannelPrepareMath& math) noexcept {
    if(!math.exp10||!math.power)return false;
    cab::AddressSpan administrative[2];
    if(!objectSpan(&view,administrative[0])||!objectSpan(&math,administrative[1])
       ||cab::overlap(administrative[0],administrative[1]))return false;
    std::array<cab::AddressSpan,10> writable;
    unsigned count=0;
    auto addWritable=[&](const auto* pointer) noexcept {
        cab::AddressSpan span;
        if(!objectSpan(pointer,span)||!disjoint(span,administrative,2)
           ||!disjoint(span,writable.data(),count))return false;
        writable[count++]=span;return true;
    };
    if(!addWritable(&view.channel))return false;
    for(const auto& bank:view.ir)
        for(const auto* owner:bank)if(!addWritable(owner))return false;
    for(const auto& control:view.controls)
        if(!addWritable(&control.stereoActive))return false;
    for(const auto& control:view.controls) {
        const float* input[]={&control.affineCurrent,&control.phaseCurrent,
            &control.stereoCurrent,&control.stereoMinimum,&control.stereoMaximum,
            &control.stereoSkew,&control.panCurrent};
        for(const auto* scalar:input) {
            cab::AddressSpan span;
            if(!objectSpan(scalar,span)||!disjoint(span,administrative,2)
               ||!disjoint(span,writable.data(),count))return false;
        }
    }
    return true;
}

// The Source SNAP writes Fs before reading its old target. Only a target more
// than epsilon away is replaced, and then the CHOSEN target becomes current.
// No millisecond scheduler or extra current/target reseed belongs here.
bool snap(cab::PhysicalGain& gain,float Fs,float desired) noexcept {
    gain.timing.sampleRate=Fs;
    const float old=gain.value.target;
    if(!cab::finite(old)||!cab::finite(desired))return false;
    const float difference=desired==0.f?std::fabs(old)
        :desired==1.f?std::fabs(cab::add(old,-1.f))
        :std::fabs(cab::sub(old,desired));
    if(!cab::finite(difference))return false;
    if(difference>cab::gainEpsilon)gain.value.target=desired;
    gain.value.current=gain.value.target;
    gain.value.remainingSamples=0.f;
    return true;
}

bool levelTarget(const ChannelBankPrepareControls& control,
                 const ChannelPrepareMath& math,float& target) noexcept {
    //1776dd4..6e08 (repeated at7080/7310): FRINTA precedes the affine read.
    const float phase=control.phaseCurrent;
    if(!cab::finite(phase))return false;
    const float roundedPhase=std::round(phase);
    const float input=control.affineCurrent;
    if(!cab::finite(input))return false;
    const float exponent=std::fma(input,cab::fromBits(0x3d4ccccdu),
                                cab::fromBits(0xbe99999au));
    if(!cab::finite(exponent))return false;
    float value=0.f;
    if(!math.exp10(exponent,value)||!cab::finite(value))return false;
    target=roundedPhase>0.f?-value:value;
    return true;
}

bool stereoFlag(const ChannelBankPrepareControls& control,
                const ChannelPrepareMath& math,bool& flag) noexcept {
    const float value=control.stereoCurrent,minimum=control.stereoMinimum,
        maximum=control.stereoMaximum,skew=control.stereoSkew;
    if(!cab::finite(value)||!cab::finite(minimum)||!cab::finite(maximum)
       ||!cab::finite(skew))return false;
    const float numerator=cab::sub(value,minimum),denominator=cab::sub(maximum,minimum);
    if(!cab::finite(numerator)||!cab::finite(denominator)||denominator==0.f)
        return false;
    const float ratio=cab::div(numerator,denominator);
    if(!cab::finite(ratio))return false;
    // FMINNM(ratio,1), FMAXNM(result,+0), including the -0 tie, in this finite
    // admitted domain. This is NOT the public FloatMapping inverse shortcut.
    const float clipped=ratio<1.f?ratio:1.f;
    const float normalized=clipped>0.f?clipped:0.f;
    float powered=0.f;
    if(!math.power(normalized,skew,powered)||!cab::finite(powered))return false;
    const float chosen=skew!=1.f?powered:normalized;
    flag=std::round(chosen)>0.f;
    return true;
}

bool prepareIR(cab::IRState& owner) noexcept {
    // L138 is the SWITCH byte. L120 dirty is deliberately preserved.
    owner.micSwitchPending=false;
    owner.loaderGain.timing.sampleRate=cab::fromBits(0x473b8000u);
    owner.loaderGain.timing.smoothingMilliseconds=cab::fromBits(0x41c80000u);
    if(!snap(owner.loaderGain,owner.loaderGain.timing.sampleRate,1.f))return false;
    owner.currentMicrophone=owner.requestedMicrophone;
    // L100/104 -> L108/10c are copies, not new floating point arithmetic.
    std::memcpy(&owner.grid.position,&owner.grid.targetPosition,sizeof(float));
    std::memcpy(&owner.grid.distance,&owner.grid.targetDistance,sizeof(float));
    owner.grid.positionIncrement=0.f;
    owner.grid.distanceIncrement=0.f;
    owner.grid.remaining=0;
    // Conditional conforming _bzero contract for the exact actual destinations.
    // The six OWN IR owners supply the corresponding storage without a pointer
    // guess, Source ABI, coefficient readiness or asset-bank substitution.
    std::memset(owner.fir.history.data(),0,sizeof(owner.fir.history));
    owner.fir.cursor=0;
    owner.historyCleared=true;
    std::memset(owner.work.data(),0,sizeof(owner.work));
    return true;
}
} // namespace

ChannelPrepareMath systemChannelPrepareMath() noexcept {
    return {systemExp10,systemPower};
}

bool prepareChannel(const ChannelPrepareState& view,float Fs,
                    const ChannelPrepareMath& math) noexcept {
    if(!cab::finite(Fs)||!(Fs>0.f)||!structuralAdmission(view,math))return false;
    for(unsigned k=0;k<cab::channelBanks;++k) {
        const auto& control=view.controls[k];
        auto& bank=view.channel.banks[k];
        float target=0.f;
        if(!levelTarget(control,math,target)||!snap(bank.sharedLevelPhase,Fs,target))
            return false;
        bool stereo=false;
        if(!stereoFlag(control,math,stereo))return false;
        control.stereoActive=static_cast<std::uint8_t>(stereo);
        // Actual order P214,P228,P250,P23c. These roles are fixed by the
        // actual PROCESS consumers, not field order in the OWN struct.
        if(!snap(bank.panLeft,Fs,0.f)||!snap(bank.panRight,Fs,0.f)
           ||!snap(bank.merge,Fs,0.f)||!snap(bank.preRight,Fs,0.f))return false;
        // All three saved pan helpers are instruction-identical modulo control
        // addresses. The stereo route does not read the unused pan scalar.
        if(!cab::scheduleChannelPanTargets(bank,stereo?0.f:control.panCurrent,stereo))
            return false;
        if(!prepareIR(*view.ir[k][0])||!prepareIR(*view.ir[k][1]))return false;
    }
    // No valid-index clamp: Source copies raw requested and gives all three
    // selection clocks a zero target when that value is outside0/1/2.
    const auto requested=view.channel.requested;
    view.channel.current=requested;
    for(unsigned k=0;k<cab::channelBanks;++k)
        if(!snap(view.channel.selection[k],Fs,requested==k?1.f:0.f))return false;
    // Last _bzero(U+d1e4,3072) covers six128-float histories, not head/lag.
    for(auto& pair:view.channel.delays) {
        std::memset(pair.left.data(),0,sizeof(pair.left));
        std::memset(pair.right.data(),0,sizeof(pair.right));
    }
    return true;
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
