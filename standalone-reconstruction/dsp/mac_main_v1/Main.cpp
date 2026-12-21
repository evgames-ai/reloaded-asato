#include "Main.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include <math.h>

namespace reloaded::dsp::experimental::mac_main_v1 {
namespace {
namespace prep=::reloaded::dsp::experimental::mac_room_prepare_v1;
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
static_assert(sizeof(std::uint32_t)==4&&sizeof(std::int32_t)==4);
static_assert(cab::blockSize==32&&cab::channelBanks==3);
constexpr std::size_t audioBytes=32*sizeof(float);

template<std::size_t N>struct Admission {
    std::array<cab::AddressSpan,N> spans;
    std::size_t count=0;
    bool extent(cab::AddressSpan span) noexcept {
        if(count==N||span.begin>=span.end)return false;
        for(std::size_t j=0;j<count;++j)if(cab::overlap(span,spans[j]))return false;
        spans[count++]=span;return true;
    }
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(count==N||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(pointer,bytes,span))return false;
        return extent(span);
    }
    template<class T>bool object(const T& object) noexcept {
        return add(&object,sizeof(T),alignof(T));
    }
    template<class T>bool pointed(const T* object) noexcept {
        return add(object,sizeof(T),alignof(T));
    }
};
template<class T>bool arrayAddress(const T* values,std::size_t count) noexcept {
    cab::AddressSpan unused;
    return count<=std::numeric_limits<std::size_t>::max()/sizeof(T)
        &&!(reinterpret_cast<std::uintptr_t>(values)&(alignof(T)-1u))
        &&cab::addressSpan(values,count*sizeof(T),unused);
}
std::array<const float*,12> controlAddresses(const prep::WidePrepareControls& c) noexcept {
    return {&c.dryScale,&c.dryPan,&c.predelay,&c.diffusion,&c.earlyFeedback,&c.decay,
            &c.firstValue,&c.firstGain,&c.secondValue,&c.secondGain,&c.phaseRate,&c.depth};
}

bool binding(const MainState& s) noexcept {
    const auto& g=s.graph;const auto& wide=g.wide;
    if(&wide.fdn.network!=&wide.room.network||&g.base.mode!=&g.finish.flagA
       ||wide.filtersInCallOrder[0]!=&g.prework.common.f2.pair
       ||wide.filtersInCallOrder[1]!=&g.prework.common.f1.pair
       ||&g.prework.common.f2.pair.network!=&wide.room.network.filters[0]
       ||&g.prework.common.f1.pair.network!=&wide.room.network.filters[1])return false;
    const auto controls=comp::bindWideControls(g.prework.auxiliary,g.prework.common.final11);
    if(!controls||controlAddresses(*controls)!=controlAddresses(wide.controls))return false;
    if(!g.channels[0]||!g.channels[1]||g.channels[0]==g.channels[1]
       ||&g.channels[0]->channel==&g.channels[1]->channel)return false;
    for(unsigned index=0;index<6;++index) {
        const auto* bank=g.prework.banks[index];
        if(!bank||bank->bank!=index%3u
           ||!arrayAddress(bank->controls.data(),bank->controls.size()))return false;
        for(unsigned previous=0;previous<index;++previous)
            if(bank==g.prework.banks[previous])return false;
        const auto& channel=*g.channels[index/3];const unsigned b=index%3;
        if(channel.ir[b][0]!=&bank->first||channel.ir[b][1]!=&bank->second
           ||!bank->controls[1]||!bank->controls[5]||!bank->controls[6])return false;
        const auto& c=channel.controls[b];
        if(&c.affineCurrent!=&bank->controls[1]->requested
           ||&c.phaseCurrent!=&bank->controls[5]->requested
           ||&c.stereoCurrent!=&bank->controls[6]->requested)return false;
    }
    return true;
}

bool storage(const float* left,const float* right,const MainState& s,
             const MainWork& w,
             std::span<const cab::AddressSpan> additional={}) noexcept {
    if(!binding(s))return false;
    const auto& g=s.graph;const auto& v=g.wide;
    Admission<256> a;
    if(!a.object(s)||!a.object(w)||!a.add(left,audioBytes,alignof(float))
       ||!a.add(right,audioBytes,alignof(float))||!a.object(g)||!a.object(v)
       ||!a.object(v.fdn)||!a.object(v.fdn.predelay)||!a.object(v.fdn.early)
       ||!a.object(v.room)||!a.object(v.flagGains)||!a.object(v.postGains)
       ||!a.object(v.selectedSend)||!a.object(s.liveSendSelector)
       ||!a.object(s.cachedSendSelector)||!a.object(s.periodicCounter)
       ||!a.object(g.prework)||!a.object(g.prework.common)||!a.object(g.prework.auxiliary)
       ||!a.object(g.base)||!a.object(g.finish)||!a.object(g.base.mode)
       ||!a.object(g.prework.common.f2)||!a.object(g.prework.common.f1)
       ||!a.object(g.prework.common.f2.pair)||!a.object(g.prework.common.f1.pair))return false;
    for(unsigned ch=0;ch<2;++ch) {
        if(!a.object(*g.channels[ch])||!a.object(g.channels[ch]->channel))return false;
        for(unsigned b=0;b<cab::channelBanks;++b) {
            const auto& bank=*g.prework.banks[3*ch+b];
            if(!a.object(bank)||!a.add(bank.controls.data(),7*sizeof(cab::ScalarRecord*),
                                      alignof(cab::ScalarRecord*))
               ||!a.object(bank.first)||!a.object(bank.second))return false;
            for(const auto* selector:s.bufferSelectors[ch][b])
                if(!a.pointed(selector))return false;
        }
    }
    for(const auto span:additional)if(!a.extent(span))return false;
    // Views/tables/record fields not covered by these exact spans retain the
    // caller's global ownership/lifetime premise. No VM/context probe occurs.
    return true;
}
bool finiteBlock(const float* values) noexcept {
    for(unsigned i=0;i<32;++i)if(!cab::finite(values[i]))return false;
    return true;
}
bool finitePair(const cab::ChannelStereoBlock& values) noexcept {
    return finiteBlock(values.left.data())&&finiteBlock(values.right.data());
}
bool gainChecked(cab::ChannelStereoBlock& values,cab::PhysicalGain& gain) noexcept {
    const auto& value=gain.value;
    if(!cab::finite(value.current)||!cab::finite(value.target))return false;
    const float gap=cab::sub(value.target,value.current);
    if(!cab::finite(gap))return false;
    // Remaining is consumed only when the actual first epsilon test passes.
    if(std::fabs(gap)>cab::gainEpsilon&&!cab::finite(value.remainingSamples))return false;
    cab::stereo32(values.left.data(),values.right.data(),gain);
    // Outside the finite-intermediate domain this is explicit OWN rejection;
    // the kernel's earlier clock/Work effects are deliberately not undone.
    return finitePair(values)&&cab::finite(value.current)&&cab::finite(value.target)
        &&cab::finite(value.remainingSamples);
}

cab::ChannelIRViews channelIR(const MainState& s,unsigned channel) noexcept {
    cab::ChannelIRViews views{};
    const auto& owner=s.graph.channels[channel]->channel;
    const auto current=owner.current;
    if(current<cab::channelBanks) {
        for(unsigned m=0;m<2;++m) {
            auto& ir=*s.graph.channels[channel]->ir[current][m];
            views[current][m]={&ir.fir,&ir.loaderGain,
                               *s.bufferSelectors[channel][current][m],ir.coefficientsReady};
        }
    }
    // Other entries are disengaged and never consumed by processChannel32's
    // qualified stable-current/no-callback graph, not substitute FIR inputs.
    return views;
}
struct PredelayContext {rm::PredelayState& state;rm::PredelayWork& work;};
struct EarlyContext {rm::EarlyState& state;rm::EarlyWork& work;};
bool predelay(void* pointer,rm::RoomBlock& input) noexcept {
    auto& c=*static_cast<PredelayContext*>(pointer);
    return rm::processPredelay32(input.data(),c.state,c.work);
}
bool early(void* pointer,rm::RoomBlock& input,rm::RoomBlock& left,rm::RoomBlock& right) noexcept {
    auto& c=*static_cast<EarlyContext*>(pointer);
    return rm::processEarly32(input.data(),left.data(),right.data(),c.state,c.work);
}
bool mix(float* output,const float* b,const float* a,const float* room) noexcept {
    for(unsigned i=0;i<32;++i) {
        const float first=cab::add(b[i],a[i]);
        if(!cab::finite(first))return false;
        const float final=cab::add(first,room[i]);
        if(!cab::finite(final))return false;
        output[i]=final;
    }
    return true;
}
bool addPreserved(float* output,const float* z) noexcept {
    for(unsigned i=0;i<32;++i) {
        const float sum=cab::add(output[i],z[i]);
        if(!cab::finite(sum))return false;
        output[i]=sum;
    }
    return true;
}
} // namespace

bool admitMainStorage32(const float* left,const float* right,const MainState& state,
                        const MainWork& work,
                        std::span<const cab::AddressSpan> additional) noexcept {
    return storage(left,right,state,work,additional);
}

bool advancePeriodicSend(std::uint32_t& counter,const std::uint32_t& liveSelector,
                         std::uint32_t& cachedSelector,cab::PhysicalGain& gain,
                         std::uint32_t& selected) noexcept {
    Admission<5> a;
    if(!a.object(counter)||!a.object(liveSelector)||!a.object(cachedSelector)
       ||!a.object(gain)||!a.object(selected))return false;
    const std::uint32_t next=counter+1u;
    counter=next;
    std::uint32_t selector;
    if(next>150u) {
        selector=liveSelector;cachedSelector=selector;
        gain.timing.smoothingMilliseconds=50.f; // BEFORE target admission/test.
        const float oldTarget=gain.value.target;
        if(!cab::finite(oldTarget))return false;
        const float gap=cab::add(oldTarget,-1.f);
        if(!cab::finite(gap))return false;
        if(std::fabs(gap)>cab::gainEpsilon) {
            gain.value.target=1.f; // BEFORE fresh Fs and scheduler work.
            const float fs=gain.timing.sampleRate;
            if(!cab::finite(fs))return false;
            const float duration=cab::mul(fs,cab::fromBits(0x3d4ccccdu));
            if(!cab::finite(duration))return false;
            const float n=std::floor(duration);
            const float remainder=::fmodf(n,32.f);
            if(!cab::finite(n)||!cab::finite(remainder))return false;
            const float plus=cab::add(n,32.f);
            if(!cab::finite(plus))return false;
            const float chosen=remainder<16.f?n:plus;
            const float difference=cab::sub(chosen,remainder);
            if(!cab::finite(difference))return false;
            const float remaining=std::round(difference);
            if(!cab::finite(remaining))return false;
            gain.value.remainingSamples=remaining;
        }
    } else selector=cachedSelector;
    selected=selector;
    return true;
}

bool processMain32(float* left,float* right,const MainState& state,MainWork& work) noexcept {
    if(!storage(left,right,state,work)||!finiteBlock(left)||!finiteBlock(right))return false;
    std::memcpy(work.a.left.data(),left,audioBytes);std::memcpy(work.a.right.data(),right,audioBytes);
    std::memcpy(work.b.left.data(),left,audioBytes);std::memcpy(work.b.right.data(),right,audioBytes);
    std::memcpy(work.z.left.data(),left,audioBytes);std::memcpy(work.z.right.data(),right,audioBytes);
    auto& wide=state.graph.wide;
    if(!gainChecked(work.z,wide.postGains[2])||!gainChecked(work.a,wide.flagGains[0])
       ||!gainChecked(work.b,wide.flagGains[1]))return false;

    const auto first=channelIR(state,0);
    if(!cab::processChannel32(work.a.left.data(),work.a.right.data(),
                              state.graph.channels[0]->channel,first,work.channels[0]))return false;
    const auto second=channelIR(state,1);
    if(!cab::processChannel32(work.b.left.data(),work.b.right.data(),
                              state.graph.channels[1]->channel,second,work.channels[1]))return false;

    std::uint32_t selector=0;
    if(!advancePeriodicSend(state.periodicCounter,state.liveSendSelector,
                             state.cachedSendSelector,wide.selectedSend,selector))return false;
    const unsigned bank=selector==1u?1u:selector==2u?2u:0u;
    const auto& send0=state.graph.channels[0]->channel.banks[bank].roomSend;
    const auto& send1=state.graph.channels[1]->channel.banks[bank].roomSend;
    std::memcpy(work.send.left.data(),send0.data(),audioBytes);
    std::memcpy(work.send.right.data(),send1.data(),audioBytes);
    if(!finitePair(work.send)||!gainChecked(work.send,wide.selectedSend))return false;

    PredelayContext p{wide.fdn.predelay,work.predelay};
    EarlyContext e{wide.fdn.early,work.early};
    const rm::RoomProviders providers{&p,predelay,&e,early,nullptr,rm::systemSine};
    if(!rm::processRoom32(work.send.left.data(),work.send.right.data(),wide.room,providers,work.room))
        return false;
    if(!mix(work.output.left.data(),work.b.left.data(),work.a.left.data(),work.send.left.data())
       ||!mix(work.output.right.data(),work.b.right.data(),work.a.right.data(),work.send.right.data()))
        return false;
    if(!gainChecked(work.output,wide.postGains[0])||!gainChecked(work.output,wide.postGains[1]))return false;
    if(!addPreserved(work.output.left.data(),work.z.left.data())
       ||!addPreserved(work.output.right.data(),work.z.right.data()))return false;
    std::memcpy(left,work.output.left.data(),audioBytes);
    std::memcpy(right,work.output.right.data(),audioBytes);
    return true;
}
} // namespace reloaded::dsp::experimental::mac_main_v1
