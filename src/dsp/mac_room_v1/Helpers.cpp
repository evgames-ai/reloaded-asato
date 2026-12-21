#include "Helpers.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::experimental::mac_room_v1 {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
bool blockSpan(const float* p,ar::AddressSpan& out) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p)&3u)&&ar::addressSpan(p,32*sizeof(float),out);
}
bool finiteBlock(const float* p) noexcept {
    for(unsigned i=0;i<32;++i)if(!ar::finite(p[i]))return false;
    return true;
}
bool finiteGain(const PhysicalGain& g) noexcept {
    return ar::finite(g.value.current)&&ar::finite(g.value.target)&&ar::finite(g.value.remainingSamples);
}
template<std::size_t N>bool disjoint(const std::array<ar::AddressSpan,N>& spans) noexcept {
    for(unsigned i=0;i<N;++i)for(unsigned j=0;j<i;++j)if(ar::overlap(spans[i],spans[j]))return false;
    return true;
}
}
bool processPredelay32(float* values,PredelayState& state,PredelayWork& work) noexcept {
    ar::AddressSpan in,s,w;
    if(!blockSpan(values,in)||!ar::addressSpan(&state,sizeof(state),s)
       ||!ar::addressSpan(&work,sizeof(work),w)||!disjoint(std::array{in,s,w})
       ||!finiteBlock(values)||state.head>=helperRingSize||state.active>1
       ||!finiteGain(state.gains[0])||!finiteGain(state.gains[1]))return false;
    for(unsigned path=0;path<2;++path) {
        const std::uint32_t first=state.head-state.delaySamples[path];
        for(unsigned i=0;i<32;++i) {
            const float value=state.history[(first+i)&(helperRingSize-1u)];
            if(!ar::finite(value))return false;
            work.delayed[path][i]=value;
        }
        ar::mono32(work.delayed[path].data(),state.gains[path]);
        if(!finiteBlock(work.delayed[path].data())||!finiteGain(state.gains[path]))return false;
    }
    if(state.pending) {
        const auto& old=state.gains[state.active].value;
        const float difference=ar::sub(old.target,old.current);
        if(!ar::finite(difference))return false;
        if(std::fabs(difference)<=ar::gainEpsilon||old.remainingSamples<=0.f) {
            state.active=1u-state.active;
            if(ar::scheduleTarget(state.gains[state.active],1.f)==ar::TargetResult::unsupported)return false;
            state.pending=false;
        }
    }
    const auto head=state.head;
    for(unsigned i=0;i<32;++i)std::memcpy(&state.history[(head+i)&(helperRingSize-1u)],values+i,4);
    state.head=(head+32u)&(helperRingSize-1u);
    for(unsigned i=0;i<32;++i) {
        work.output[i]=ar::add(work.delayed[1][i],work.delayed[0][i]);
        if(!ar::finite(work.output[i]))return false;
    }
    std::memcpy(values,work.output.data(),sizeof(work.output));return true;
}
bool processEarly32(const float* mono,float* left,float* right,EarlyState& state,EarlyWork& work) noexcept {
    ar::AddressSpan in,l,r,s,w;
    if(!blockSpan(mono,in)||!blockSpan(left,l)||!blockSpan(right,r)
       ||!ar::addressSpan(&state,sizeof(state),s)||!ar::addressSpan(&work,sizeof(work),w)
       ||!disjoint(std::array{in,l,r,s,w})||!finiteBlock(mono))return false;
    for(unsigned channel=0;channel<2;++channel) {
        if(state.writeHeads[channel]<0||state.writeHeads[channel]>std::int32_t(helperRingSize))return false;
        for(unsigned tap=0;tap<16;++tap)
            if(!ar::finite(state.weights[channel][tap])||state.readHeads[channel][tap]<0
               ||state.readHeads[channel][tap]>std::int32_t(helperRingSize))return false;
    }
    // Both writes precede output zeroing and every tap read.
    for(unsigned channel=0;channel<2;++channel)
        if(!writeRing32(state.history[channel].data(),helperRingSize,state.writeHeads[channel],mono))return false;
    work.output[0].fill(0.f);work.output[1].fill(0.f);
    for(unsigned tap=0;tap<16;++tap)
        for(unsigned channel=0;channel<2;++channel) {
            if(!readRing32(state.history[channel].data(),helperRingSize,state.readHeads[channel][tap],
                           work.tapped.data()))return false;
            for(unsigned i=0;i<32;++i) {
                if(!ar::finite(work.tapped[i]))return false;
                work.output[channel][i]=std::fma(work.tapped[i],state.weights[channel][tap],work.output[channel][i]);
                if(!ar::finite(work.output[channel][i]))return false;
            }
        }
    std::memcpy(left,work.output[0].data(),sizeof(work.output[0]));
    std::memcpy(right,work.output[1].data(),sizeof(work.output[1]));return true;
}
bool prepareEarly(EarlyState& state,float sampleRate,
                  const std::array<float,16>& delaysLeft,const std::array<float,16>& weightsLeft,
                  const std::array<float,16>& delaysRight,const std::array<float,16>& weightsRight) noexcept {
    ar::AddressSpan s;
    if(!ar::addressSpan(&state,sizeof(state),s)||!ar::finite(sampleRate)||!(sampleRate>0.f))return false;
    const std::array<const std::array<float,16>*,4> arrays{&delaysLeft,&weightsLeft,&delaysRight,&weightsRight};
    for(const auto* p:arrays) {
        ar::AddressSpan span;
        if(!ar::addressSpan(p,sizeof(*p),span)||ar::overlap(s,span))return false;
        for(float value:*p)if(!ar::finite(value))return false;
    }
    const float factor=ar::mul(sampleRate,ar::fromBits(0x3a83126fu));
    if(!ar::finite(factor))return false;
    std::array<std::array<std::int32_t,16>,2> heads;
    for(unsigned channel=0;channel<2;++channel) {
        const auto& delays=channel==0?delaysLeft:delaysRight;
        for(unsigned tap=0;tap<16;++tap) {
            const float value=ar::mul(delays[tap],factor);
            if(!ar::finite(value))return false;
            const float samples=std::floor(value);
            // Admit exactly the floor values producing an in-range head,
            // including negative offsets down to-64. No clamp is inserted.
            if(!(samples>=-64.f&&samples<=16320.f))return false;
            heads[channel][tap]=16320-static_cast<std::int32_t>(samples);
        }
    }
    state.weights={weightsLeft,weightsRight};state.readHeads=heads;
    state.writeHeads={std::int32_t(helperRingSize),std::int32_t(helperRingSize)};
    for(auto& history:state.history)history.fill(0.f);
    return true;
}
bool predelayProvider(void* context,RoomBlock& mono) noexcept {
    if(!context)return false;
    auto& owner=*static_cast<PredelayOwner*>(context);
    return processPredelay32(mono.data(),owner.state,owner.work);
}
bool earlyProvider(void* context,RoomBlock& mono,RoomBlock& left,RoomBlock& right) noexcept {
    if(!context)return false;
    auto& owner=*static_cast<EarlyOwner*>(context);
    return processEarly32(mono.data(),left.data(),right.data(),owner.state,owner.work);
}
} // namespace reloaded::dsp::experimental::mac_room_v1
