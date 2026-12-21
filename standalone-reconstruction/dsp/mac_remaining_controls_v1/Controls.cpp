#include "Controls.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include <math.h>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected remaining-control projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_remaining_controls_v1 {
namespace {
float floor32(float x) noexcept {float r;asm volatile("frintm %s0, %s1":"=w"(r):"w"(x));return r;}
float round32(float x) noexcept {float r;asm volatile("frinta %s0, %s1":"=w"(r):"w"(x));return r;}
float unsigned32(std::uint32_t x) noexcept {float r;asm volatile("ucvtf %s0, %w1":"=w"(r):"r"(x));return r;}
std::int32_t signedIndex(float x) noexcept {std::int32_t r;asm volatile("fcvtas %w0, %s1":"=r"(r):"w"(x));return r;}
std::uint32_t floorUnsigned(float x) noexcept {std::uint32_t r;asm volatile("fcvtmu %w0, %s1":"=r"(r):"w"(x));return r;}
float minimum(float a,float b) noexcept {float r;asm volatile("fminnm %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;}
float maximum(float a,float b) noexcept {float r;asm volatile("fmaxnm %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;}
void store(float& to,float from) noexcept {std::memcpy(&to,&from,4);}

bool countFromTiming(cab::PhysicalGain& gain,float fs,float ms) noexcept {
    if(!cab::finite(fs)||!cab::finite(ms))return false;
    const float scaled=cab::mul(fs,cab::fromBits(0x3a83126fu));
    const float duration=cab::mul(scaled,ms);
    if(!cab::finite(scaled)||!cab::finite(duration))return false;
    const float whole=floor32(duration),remainder=::fmodf(whole,32.f);
    if(!cab::finite(remainder))return false;
    const float upper=cab::add(whole,32.f);
    if(!cab::finite(upper))return false;
    const float difference=cab::sub(remainder<16.f?whole:upper,remainder);
    if(!cab::finite(difference))return false;
    const float count=round32(difference);
    if(!cab::finite(count))return false;
    gain.value.remainingSamples=count;return true;
}
bool countAfterTarget(cab::PhysicalGain& gain) noexcept {
    return countFromTiming(gain,gain.timing.sampleRate,gain.timing.smoothingMilliseconds);
}
bool target(cab::PhysicalGain& gain,float desired) noexcept {
    const float old=gain.value.target;
    if(!cab::finite(old)||!cab::finite(desired))return false;
    const float difference=desired==0.f?old:cab::sub(old,desired);
    if(!cab::finite(difference))return false;
    if(!(::fabsf(difference)>cab::gainEpsilon))return true;
    store(gain.value.target,desired);return countAfterTarget(gain);
}
bool panTarget(cab::PhysicalGain& gain,float factor,float scale) noexcept {
    const float old=gain.value.target;
    if(!cab::finite(old))return false;
    // Actual FMSUB tests the FUSED difference, then a separate FMUL supplies
    // the stored target. Comparing old-RN(factor*scale) is not equivalent.
    const float difference=std::fma(-factor,scale,old);
    if(!cab::finite(difference))return false;
    if(!(::fabsf(difference)>cab::gainEpsilon))return true;
    const float desired=cab::mul(factor,scale);
    if(!cab::finite(desired))return false;
    store(gain.value.target,desired);return countAfterTarget(gain);
}

template<class Dirty>
bool deliverFields(const std::uint32_t& mode,Dirty& dirty,std::uint32_t n,
                   std::uint32_t& remaining,float& requested,
                   float& increment,const float& current,float value) noexcept {
    if(!cab::finite(requested)||!cab::finite(value))return false;
    dirty=static_cast<Dirty>(static_cast<unsigned>(dirty)|unsigned(requested!=value));
    if(dirty&&n&&mode==0)remaining=n;
    store(requested,value);
    // Fresh current read follows the requested/count/dirty prefix.
    const float now=current;if(!cab::finite(now))return false;
    const float difference=cab::sub(value,now);
    if(!cab::finite(difference))return false;
    const float step=cab::div(difference,n?unsigned32(n):1.f);
    if(!cab::finite(step))return false;
    increment=step;return true;
}
bool deliver(cab::ScalarRecord& r,float value) noexcept {
    return deliverFields(r.mode,r.dirty,r.transitionSamples,r.remaining,
                         r.requested,r.increment,r.current,value);
}
bool frequency(init::FilterUpdateState& f,float value) noexcept {
    auto& r=f.controls[2];
    return deliverFields(r.mode,r.dirty,r.transitionSamples,r.remaining,
                         f.targets0123[2],r.increment,r.current,value);
}
bool requestRoom(prep::WidePrepareState& w,std::uint32_t requested) noexcept {
    auto& r=w.room;
    if(r.transitionFlag) {
        if(r.current==1&&r.requested==0) {
            r.current=0;if(!target(r.dryMaster,1.f))return false;
        } else if(r.current==0&&r.requested==1) {
            r.current=1;if(!target(r.wetMaster,1.f))return false;
        }
        r.transitionFlag=0;
    }
    if(r.requested==requested)return true;
    r.requested=requested;
    if(requested==1) {
        if(r.current==0&&!target(r.dryMaster,0.f))return false;
    } else if(r.current==1&&!target(r.wetMaster,0.f))return false;
    r.transitionFlag=1;return true;
}
bool routeRoom(const ControlState& s) noexcept {
    auto& w=s.graph.wide;auto& m=s.metadata;
    for(unsigned i=0;i<2;++i) {
        const float db=m.levelDb[i];if(!cab::finite(db))return false;
        const float exponent=cab::mul(db,cab::fromBits(0x3d4ccccdu));
        if(!cab::finite(exponent))return false;
        // Source calls exp10 EVEN for an inactive flag, then reads that flag.
        const float level=::__exp10f(exponent);
        if(!cab::finite(level))return false;
        const float desired=m.enabled[i]?level:0.f;
        if(!deliver(*s.graph.prework.common.afterAuxiliary2[i],desired))return false;
    }
    const std::uint32_t requested=(m.enabled[0]|m.enabled[1])?1u:0u;
    if(!requestRoom(w,requested))return false;
    if(m.previousAnyEnabled<requested&&!prep::resetFDN(w.fdn))return false;
    m.previousAnyEnabled=static_cast<std::uint8_t>(requested);return true;
}
bool after(const ControlState& s,unsigned i,float value) noexcept {
    if(i<4) {
        if(!cab::finite(value))return false;
        if((i&1u)==0)s.metadata.enabled[i/2]=round32(value)>0.f?1u:0u;
        else store(s.metadata.levelDb[i/2],value);
        return routeRoom(s);
    }
    const auto& p=s.graph.prework.common;
    if(i==4)return deliver(*p.final11[0],value);
    if(i==5)return frequency(p.f1,value);
    if(i==6)return frequency(p.f2,value);
    if(i!=7||!cab::finite(value))return false;
    const auto n=static_cast<std::int64_t>(signedIndex(value))
                 -static_cast<std::int64_t>(s.decayChoices.firstIndex);
    if(n<0||static_cast<std::uint64_t>(n)>=s.decayChoices.values.size())return false;
    return deliver(*p.final11[3],s.decayChoices.values[static_cast<std::size_t>(n)]);
}
bool predelay(prep::WidePrepareState& w,float value) noexcept {
    if(!cab::finite(value)||!cab::finite(w.predelaySourceFs))return false;
    const float clamped=maximum(value,1.f);
    const float adjusted=std::fma(clamped,cab::fromBits(0x3a83126fu),cab::fromBits(0x3aaeb80fu));
    const float duration=cab::mul(w.predelaySourceFs,adjusted);
    if(!cab::finite(adjusted)||!cab::finite(duration))return false;
    const std::uint32_t count=floorUnsigned(duration);
    auto& p=w.fdn.predelay;
    // Domain of this recovered two-slot OWN owner, before indexed writes.
    if(p.active>1)return false;
    p.delaySamples[1-p.active]=count>32?count:32;
    if(p.pending)return true;
    auto& gain=p.gains[p.active];const float old=gain.value.target;
    if(!cab::finite(old))return false;
    if(::fabsf(old)>cab::gainEpsilon) {
        // This entry snapshots BOTH timing words BEFORE its target0 store.
        // The other recovered gain setters load timing AFTER their store.
        const float fs=gain.timing.sampleRate,ms=gain.timing.smoothingMilliseconds;
        gain.value.target=0.f;
        if(!countFromTiming(gain,fs,ms))return false;
    }
    p.pending=true;return true;
}
bool final(const ControlState& s,unsigned i,float value) noexcept {
    auto& w=s.graph.wide;auto& n=w.room.network;
    const auto records=s.graph.prework.common.final11;
    switch(i) {
    case 0:return predelay(w,value);
    case 1:store(n.diffusion,value);return true;
    case 2:store(n.earlyFeedback,value);return true;
    case 3:return prep::prepareDecay(w.fdn,value);
    case 4:return prep::prepareFirstGroup(w.fdn,value,records[5]->requested);
    case 5:return prep::prepareFirstGroup(w.fdn,records[4]->requested,value);
    case 6:return prep::prepareSecondGroup(w.fdn,value,records[7]->requested);
    case 7:return prep::prepareSecondGroup(w.fdn,records[6]->requested,value);
    case 8: {
        if(!cab::finite(value)||!cab::finite(w.modulationSourceFs))return false;
        const float product=cab::mul(value,cab::fromBits(0x43490fdbu));
        if(!cab::finite(product))return false;
        const float increment=cab::div(product,w.modulationSourceFs);
        if(!cab::finite(increment))return false;
        store(w.modulationSourceRate,value);n.phaseIncrement=increment;return true;
    }
    case 9:store(n.depth,value);return true;
    case 10: {
        if(!cab::finite(value))return false;
        const float twice=cab::add(value,value);
        const float reverse=std::fma(-value,2.f,2.f);
        if(!cab::finite(twice)||!cab::finite(reverse))return false;
        n.earlyScale=minimum(twice,1.f);n.lateScale=minimum(reverse,1.f);return true;
    }
    default:return false;
    }
}
bool auxiliary(const ControlState& s,unsigned i,float value) noexcept {
    if(i>1)return false;
    auto& w=s.graph.wide;
    // The reached cache store precedes every arithmetic/other-cache load.
    store(i==0?w.cachedDryScale:w.cachedDryPan,value);
    const float pan=w.cachedDryPan,scale=w.cachedDryScale;
    if(!cab::finite(pan)||!cab::finite(scale))return false;
    const float right=minimum(std::fma(pan,cab::fromBits(0x3c23d70au),1.f),1.f);
    const float left=minimum(std::fma(-pan,cab::fromBits(0x3c23d70au),1.f),1.f);
    if(!cab::finite(left)||!cab::finite(right))return false;
    return panTarget(w.room.dryLeft,left,scale)&&panTarget(w.room.dryRight,right,scale);
}
struct Admission {
    std::array<cab::AddressSpan,52> spans{};unsigned size=0;
    bool add(const void* p,std::size_t bytes,std::size_t alignment) noexcept {
        cab::AddressSpan span;
        if(size==spans.size()||(reinterpret_cast<std::uintptr_t>(p)&(alignment-1u))
           ||!cab::addressSpan(p,bytes,span))return false;
        for(unsigned i=0;i<size;++i)if(cab::overlap(span,spans[i]))return false;
        spans[size++]=span;return true;
    }
    template<class T>bool object(const T& x) noexcept {return add(&x,sizeof(x),alignof(T));}
    template<std::size_t N>bool records(comp::PreworkRecords<N> t) noexcept {
        if(!add(t.data(),N*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*)))return false;
        for(const auto* r:t)if(!add(r,sizeof(*r),alignof(cab::ScalarRecord)))return false;
        return true;
    }
};
}

bool detail::admit(const ControlState& s,const void* binding,std::size_t bindingBytes) noexcept {
    const auto& g=s.graph;const auto& w=g.wide;const auto& p=g.prework.common;
    if(&w.fdn.network!=&w.room.network
       ||&p.f2.pair!=w.filtersInCallOrder[0]||&p.f1.pair!=w.filtersInCallOrder[1]
       ||&p.f2.pair.network!=&w.room.network.filters[0]
       ||&p.f1.pair.network!=&w.room.network.filters[1])return false;
    Admission a;
    if(binding&&!a.add(binding,bindingBytes,alignof(Binding)))return false;
    if(!a.object(g)||!a.object(w)||!a.object(w.room)||!a.object(w.fdn)
       ||!a.object(w.fdn.predelay)||!a.object(w.fdn.early)
       ||!a.object(g.prework)||!a.object(p)||!a.object(g.prework.auxiliary)
       ||!a.records(p.afterModules8)||!a.records(p.afterAuxiliary2)
       ||!a.records(p.final11)||!a.records(g.prework.auxiliary.controls)
       ||!a.object(p.f2)||!a.object(p.f1)||!a.object(p.f2.pair)||!a.object(p.f1.pair)
       ||!a.object(s.metadata)||!a.object(s.decayChoices))return false;
    const auto values=s.decayChoices.values;
    if(values.empty()||values.size()>std::numeric_limits<std::size_t>::max()/sizeof(float)
       ||!a.add(values.data(),values.size_bytes(),alignof(float)))return false;
    const auto& c=w.controls;const auto aux=g.prework.auxiliary.controls;
    const std::array<const float*,12> actual{
        &c.dryScale,&c.dryPan,&c.predelay,&c.diffusion,&c.earlyFeedback,&c.decay,
        &c.firstValue,&c.firstGain,&c.secondValue,&c.secondGain,&c.phaseRate,&c.depth};
    if(actual[0]!=&aux[0]->requested||actual[1]!=&aux[1]->requested)return false;
    for(unsigned i=0;i<10;++i)if(actual[i+2]!=&p.final11[i]->requested)return false;
    return true;
}
bool apply(const ControlState& s,Group group,unsigned i,float value) noexcept {
    switch(group) {
    case Group::afterModules:return i<8&&after(s,i,value);
    case Group::afterAuxiliary:
        return i<2&&target(i==0?s.graph.wide.room.wetLeft:s.graph.wide.room.wetRight,value);
    case Group::final:return final(s,i,value);
    case Group::auxiliary:return auxiliary(s,i,value);
    }
    return false;
}
template<unsigned I>void Binding::call(void* p,float value) noexcept {
    auto& self=*static_cast<Binding*>(p);
    constexpr Group group=I<8?Group::afterModules:I<10?Group::afterAuxiliary:I<21?Group::final:Group::auxiliary;
    constexpr unsigned index=I<8?I:I<10?I-8:I<21?I-10:I-21;
    if(!self.supported()||!apply(self.state_,group,index,value))self.failed_=true;
}
bool Binding::support(const void* p) noexcept {return static_cast<const Binding*>(p)->supported();}
bool Binding::install() noexcept {
    if(installed_||failed_||!detail::admit(state_,this,sizeof(*this))) {failed_=true;return false;}
    const std::array<void(*)(void*,float) noexcept,23> calls{
        call<0>,call<1>,call<2>,call<3>,call<4>,call<5>,call<6>,call<7>,call<8>,call<9>,
        call<10>,call<11>,call<12>,call<13>,call<14>,call<15>,call<16>,call<17>,call<18>,
        call<19>,call<20>,call<21>,call<22>};
    const auto& p=state_.graph.prework.common;
    for(unsigned i=0;i<23;++i) {
        auto* r=i<8?p.afterModules8[i]:i<10?p.afterAuxiliary2[i-8]:i<21?p.final11[i-10]:state_.graph.prework.auxiliary.controls[i-21];
        r->callback=calls[i];r->context=this;r->supportProbe=support;
    }
    installed_=true;return true;
}
} // namespace reloaded::dsp::experimental::mac_remaining_controls_v1
