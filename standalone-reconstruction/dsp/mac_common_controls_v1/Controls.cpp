#include "Controls.hpp"
#include "../mac_cab_v1/PhysicalGain.hpp"
#include "../mac_cab_v1/IRUpdate.hpp"
#include "../mac_room_composition_v1/Prework.hpp"
#include <cstddef>
#include <cstring>
#include <math.h>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected common callback projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_common_controls_v1 {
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
std::uint32_t roundedUnsigned32(float value) noexcept {
    std::uint32_t out;asm volatile("fcvtau %w0, %s1":"=r"(out):"w"(value));return out;
}
float minimum32(float a,float b) noexcept {
    float out;asm volatile("fminnm %s0, %s1, %s2":"=w"(out):"w"(a),"w"(b));return out;
}
float maximum32(float a,float b) noexcept {
    float out;asm volatile("fmaxnm %s0, %s1, %s2":"=w"(out):"w"(a),"w"(b));return out;
}
void rawStore(float& target,float value) noexcept {std::memcpy(&target,&value,4);}

// Shared final FRINTM/fmod32/FADD/FCSEL/FSUB/FRINTA graph. Its caller
// already stored a changed target. No generic late-commit scheduler is used.
bool countFromDuration(cab::PhysicalGain& gain,float duration) noexcept {
    if(!cab::finite(duration))return false;
    const float whole=floor32(duration);
    const float remainder=::fmodf(whole,32.f);
    if(!cab::finite(remainder))return false;
    const float upper=cab::add(whole,32.f); // Executed even if unselected.
    if(!cab::finite(upper))return false;
    const float difference=cab::sub(remainder<16.f?whole:upper,remainder);
    if(!cab::finite(difference))return false;
    const float count=round32(difference);
    if(!cab::finite(count))return false;
    gain.value.remainingSamples=count;
    return true;
}
bool countAfterTarget(cab::PhysicalGain& gain) noexcept {
    const float fs=gain.timing.sampleRate,ms=gain.timing.smoothingMilliseconds;
    if(!cab::finite(fs)||!cab::finite(ms))return false;
    const float scaled=cab::mul(fs,cab::fromBits(0x3a83126fu));
    if(!cab::finite(scaled))return false;
    return countFromDuration(gain,cab::mul(scaled,ms));
}
bool target(cab::PhysicalGain& gain,float desired) noexcept {
    const float old=gain.value.target;
    if(!cab::finite(old)||!cab::finite(desired))return false;
    const float difference=desired==0.f?old:cab::sub(old,desired);
    if(!cab::finite(difference))return false;
    if(!(::fabsf(difference)>cab::gainEpsilon))return true;
    rawStore(gain.value.target,desired);
    return countAfterTarget(gain);
}

bool deliver(cab::ScalarRecord& record,float value) noexcept {
    const float oldRequested=record.requested;
    if(!cab::finite(oldRequested)||!cab::finite(value))return false;
    const bool changed=oldRequested!=value;
    const bool dirty=record.dirty||changed;
    const std::uint32_t n=record.transitionSamples;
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

//177767c..17778ac: flags are loaded ONCE before the branch. Post0's
// candidate is loaded only on its reached branch; later targets are fresh.
bool routeOutputs(const CommonControlState& state) noexcept {
    auto& wide=state.graph.wide;
    const std::uint8_t first=wide.flags[0],second=wide.flags[1];
    if(first||second) {
        const float desired=wide.cachedMainLevels[first&&second?0:1];
        return target(wide.postGains[0],desired)
            &&target(wide.postGains[1],1.f)&&target(wide.postGains[2],0.f);
    }
    // The neither branch never consumes Post0 or either cached main level.
    return target(wide.postGains[1],0.f)&&target(wide.postGains[2],1.f);
}
bool flag(const CommonControlState& state,unsigned index,float value) noexcept {
    if(!cab::finite(value))return false;
    const bool enabled=round32(value)>0.f;
    auto& wide=state.graph.wide;
    wide.flags[index]=enabled?1u:0u;
    if(!target(wide.flagGains[index],enabled?1.f:0.f))return false;
    return routeOutputs(state); // Tail is taken even on epsilon skip.
}

//177c878..177cc40, C=U+d180. A pending PREVIOUS request is promoted before
// comparing the new input. This is not completeChannelSelection: there is no
// settled-old-envelope test here, and the final fade targets are the OTHER
// two banks. Invalid/same indices have the exact lazy no-gain paths below.
bool requestChannelSelection(cab::ChannelState& channel,std::uint32_t requested) noexcept {
    if(channel.transitionFlag!=0) {
        const std::uint32_t current=channel.current;
        if(current<3) {
            const std::uint32_t previous=channel.requested;
            if(previous<3&&previous!=current) {
                channel.current=previous; // BEFORE target/timing admission.
                if(!target(channel.selection[previous],1.f))return false;
            }
        }
        channel.transitionFlag=0; //177ca14, only after the pending stage.
    }
    // Fresh load after the possible normal fmodf call above.
    if(channel.requested==requested)return true;
    channel.requested=requested;
    if(requested==0) {
        if(!target(channel.selection[1],0.f)||!target(channel.selection[2],0.f))return false;
    } else if(requested==1) {
        if(!target(channel.selection[0],0.f)||!target(channel.selection[2],0.f))return false;
    } else if(requested==2) {
        if(!target(channel.selection[0],0.f)||!target(channel.selection[1],0.f))return false;
    }
    // Invalid requested values also take this store without any gain read.
    channel.transitionFlag=1;
    return true;
}

bool propagateSelection(const CommonControlState& state) noexcept {
    if(!requestChannelSelection(state.graph.channels[0]->channel,state.liveSendSelector))return false;
    // Source reloads live after the first normal call, not one shared argument.
    if(!requestChannelSelection(state.graph.channels[1]->channel,state.liveSendSelector))return false;
    const std::uint32_t live=state.liveSendSelector,cached=state.cachedSendSelector;
    if(live==cached)return true;
    auto& gain=state.graph.wide.selectedSend;
    gain.timing.smoothingMilliseconds=10.f; // Before old-target test.
    const float old=gain.value.target;
    if(!cab::finite(old))return false;
    if(::fabsf(old)>cab::gainEpsilon) {
        gain.value.target=0.f;
        const float fs=gain.timing.sampleRate;
        if(!cab::finite(fs))return false;
        // Exact Source literal is3c23d70b, ONE multiply. Do not use ms here.
        if(!countFromDuration(gain,cab::mul(fs,cab::fromBits(0x3c23d70bu))))return false;
    }
    state.periodicCounter=0; // Also when target/count update was skipped.
    return true;
}
bool select(const CommonControlState& state,unsigned index,float value) noexcept {
    if(!cab::finite(value))return false;
    if(index==0)state.selectionToggle=round32(value)>0.f?1u:0u;
    else {
        const float minimum=minimum32(value,2.f);
        const float clamped=maximum32(minimum,0.f);
        state.selectionChoices[index-1]=roundedUnsigned32(clamped);
    }
    state.liveSendSelector=state.selectionChoices[state.selectionToggle?1:0];
    return propagateSelection(state);
}

struct Admission {
    std::array<cab::AddressSpan,124> spans;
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
    template<std::size_t N>bool records(comp::PreworkRecords<N> table) noexcept {
        if(!add(table.data(),N*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*)))return false;
        for(const auto* record:table)
            if(!add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
        return true;
    }
};
} // namespace

bool apply(const CommonControlState& state,unsigned index,float value) noexcept {
    if(index>30)return false;
    if(index<3)return select(state,index,value);
    if(index==3||index==13)return flag(state,index==3?0:1,value);
    const auto& bound=state.graph.prework;
    if(index>=23)return deliver(*bound.common.afterModules8[index-23],value);
    const unsigned channel=index<13?0:1;
    const unsigned local=index-(channel?14u:4u);
    if(local<3)return deliver(*bound.banks[channel*3+local]->controls[0],value);
    const unsigned child=local-2; // local3..8 -> bank controls1..6.
    for(unsigned b=0;b<3;++b)
        if(!deliver(*bound.banks[channel*3+b]->controls[child],value))return false;
    return true;
}

template<unsigned Index>void Binding::call(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    if(!self.supported()||!apply(self.state_,Index,value))self.failed_=true;
}
bool Binding::support(const void* p) noexcept {
    return static_cast<const Binding*>(p)->supported();
}
auto Binding::callbackFor(unsigned index) noexcept -> void(*)(void*,float) noexcept {
    const std::array<void(*)(void*,float) noexcept,31> callbacks{
        call<0>,call<1>,call<2>,call<3>,call<4>,call<5>,call<6>,call<7>,
        call<8>,call<9>,call<10>,call<11>,call<12>,call<13>,call<14>,call<15>,
        call<16>,call<17>,call<18>,call<19>,call<20>,call<21>,call<22>,call<23>,
        call<24>,call<25>,call<26>,call<27>,call<28>,call<29>,call<30>};
    return index<callbacks.size()?callbacks[index]:nullptr;
}
bool Binding::owns(unsigned index,const cab::ScalarRecord& record) const noexcept {
    return supported()&&index<31&&state_.graph.prework.common.first31[index]==&record
        &&record.callback==callbackFor(index)&&record.context==this
        &&record.supportProbe==support;
}

bool Binding::install() noexcept {
    const auto& graph=state_.graph;
    Admission a;
    if(installed_||failed_||!a.object(*this)||!a.object(graph)||!a.object(graph.wide)
       ||!a.object(graph.prework)||!a.object(graph.prework.common)
       ||!a.records(graph.prework.common.first31)||!a.records(graph.prework.common.afterModules8)
       ||!a.object(graph.wide.flagGains)||!a.object(graph.wide.postGains)
       ||!a.object(graph.wide.selectedSend)||!a.object(state_.selectionToggle)
       ||!a.object(state_.selectionChoices)||!a.object(state_.liveSendSelector)
       ||!a.object(state_.cachedSendSelector)||!a.object(state_.periodicCounter)) {
        failed_=true;return false;
    }
    for(unsigned c=0;c<2;++c) {
        const auto* channel=graph.channels[c];
        if(!channel||!a.object(*channel)||!a.object(channel->channel)) {
            failed_=true;return false;
        }
        for(unsigned b=0;b<3;++b) {
            const auto* bank=graph.prework.banks[c*3+b];
            if(!bank||bank->bank!=b||channel->ir[b][0]!=&bank->first
               ||channel->ir[b][1]!=&bank->second||!a.object(*bank)
               ||!a.records(bank->controls)||!a.object(bank->first)||!a.object(bank->second)) {
                failed_=true;return false;
            }
            const auto& controls=channel->controls[b];
            if(&controls.affineCurrent!=&bank->controls[1]->requested
               ||&controls.phaseCurrent!=&bank->controls[5]->requested
               ||&controls.stereoCurrent!=&bank->controls[6]->requested) {
                failed_=true;return false;
            }
        }
    }
    for(unsigned i=0;i<31;++i) {
        auto& record=*graph.prework.common.first31[i];
        record.callback=callbackFor(i);record.context=this;record.supportProbe=support;
    }
    installed_=true;
    return true;
}
} // namespace reloaded::dsp::experimental::mac_common_controls_v1
