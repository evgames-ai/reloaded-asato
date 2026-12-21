#include "Primitives.hpp"
#include <algorithm>
#include <climits>
#include <cstring>

namespace reloaded::dsp::experimental::mac_room_v1 {
namespace a=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
bool floatSpan(const float* p,std::size_t count,a::AddressSpan& out) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p)&3u)
        &&count<=SIZE_MAX/sizeof(float)&&a::addressSpan(p,count*sizeof(float),out);
}
bool finiteBlock(const float* p) noexcept {
    for(unsigned i=0;i<blockSize;++i)if(!a::finite(p[i]))return false;
    return true;
}
template<class Range>bool finiteRange(const Range& r) noexcept {
    for(float x:r)if(!a::finite(x))return false;
    return true;
}
template<class State>
bool monoAdmission(const float* input,float* output,const State& state) noexcept {
    a::AddressSpan in,out,s;
    return floatSpan(input,blockSize,in)&&floatSpan(output,blockSize,out)
        &&a::addressSpan(&state,sizeof(state),s)
        &&(!a::overlap(in,out)||input==output)&&!a::overlap(in,s)&&!a::overlap(out,s)
        &&finiteBlock(input);
}
bool finiteGain(const PhysicalGain& g) noexcept {
    return a::finite(g.value.current)&&a::finite(g.value.target)
        &&a::finite(g.value.remainingSamples);
}
bool ringAdmission(const float* ring,std::uint32_t capacity,const std::int32_t& head,
                   const float* block) noexcept {
    a::AddressSpan r,h,b;
    return capacity>=blockSize&&capacity<=std::uint32_t(INT_MAX)-blockSize
        &&head>=0&&std::uint32_t(head)<=capacity
        &&floatSpan(ring,capacity,r)&&floatSpan(block,blockSize,b)
        &&a::addressSpan(&head,sizeof(head),h)&&!a::overlap(r,b)
        &&!a::overlap(r,h)&&!a::overlap(b,h);
}
}
bool processDiffuser32(const float* input,float* output,DiffuserState& state) noexcept {
    if(!monoAdmission(input,output,state)||!a::finite(state.coefficient)
       ||state.writeIndex<0||state.writeIndex>=256||state.readIndex<0||state.readIndex>=256
       ||!finiteRange(state.ring))return false;
    auto staged=state;std::array<float,blockSize> result;
    for(unsigned i=0;i<blockSize;++i) {
        const float delayed=staged.ring[unsigned(staged.readIndex)];
        // FMSUB(g,old,input) is input-(g*old); FMADD rounds once.
        const float written=std::fma(-staged.coefficient,delayed,input[i]);
        const float value=std::fma(written,staged.coefficient,delayed);
        if(!a::finite(written)||!a::finite(value))return false;
        staged.ring[unsigned(staged.writeIndex)]=written;result[i]=value;
        // Source signed remainder is equivalent only in this admitted domain.
        staged.readIndex=(staged.readIndex+1)&255;
        staged.writeIndex=(staged.writeIndex+1)&255;
    }
    state=staged;std::memcpy(output,result.data(),sizeof(result));return true;
}
bool processDamping32(float* values,DampingState& state) noexcept {
    if(!monoAdmission(values,values,state)||!a::finite(state.previousInput)
       ||!a::finite(state.previousOutput)||!a::finite(state.previousIntermediate)
       ||!a::finite(state.secondA1)||!a::finite(state.secondB0)||!a::finite(state.secondB1)
       ||!a::finite(state.firstA1)||!a::finite(state.firstB0)||!a::finite(state.firstB1))return false;
    float oldInput=state.previousInput,oldOutput=state.previousOutput,oldMid=state.previousIntermediate;
    std::array<float,blockSize> result;
    for(unsigned i=0;i<blockSize;++i) {
        const float x=values[i];
        const float feed=std::fma(state.firstB1,oldInput,a::mul(state.firstB0,x));
        const float mid=std::fma(-state.firstA1,oldMid,feed);
        const float secondFeed=std::fma(mid,state.secondB0,a::mul(state.secondB1,oldMid));
        const float value=std::fma(-state.secondA1,oldOutput,secondFeed);
        if(!a::finite(feed)||!a::finite(mid)||!a::finite(secondFeed)||!a::finite(value))return false;
        result[i]=value;oldInput=x;oldMid=mid;oldOutput=value;
    }
    state.previousInput=oldInput;state.previousIntermediate=oldMid;state.previousOutput=oldOutput;
    std::memcpy(values,result.data(),sizeof(result));return true;
}
bool processBiquadPair32(float* left,float* right,BiquadPairState& state) noexcept {
    a::AddressSpan l,r,s;
    if(!floatSpan(left,blockSize,l)||!floatSpan(right,blockSize,r)
       ||!a::addressSpan(&state,sizeof(state),s)||a::overlap(l,r)
       ||a::overlap(l,s)||a::overlap(r,s)||!finiteBlock(left)||!finiteBlock(right)
       ||!finiteGain(state.outputGain))return false;
    for(unsigned channel=0;channel<2;++channel)
        if(!finiteRange(state.coefficients[channel])||!finiteRange(state.z[channel])
           ||!a::finite(state.postScale[channel]))return false;
    auto staged=state;std::array<std::array<float,blockSize>,2> result;
    const float* inputs[2]={left,right};
    for(unsigned channel=0;channel<2;++channel) {
        const auto& c=staged.coefficients[channel];
        float z1=staged.z[channel][0],z2=staged.z[channel][1];
        for(unsigned i=0;i<blockSize;++i) {
            const float x=inputs[channel][i];
            const float value=std::fma(x,c[0],z1);
            const float next1=std::fma(-value,c[3],std::fma(x,c[1],z2));
            const float next2=std::fma(x,c[2],-a::mul(value,c[4]));
            if(!a::finite(value)||!a::finite(next1)||!a::finite(next2))return false;
            result[channel][i]=value;z1=next1;z2=next2;
        }
        staged.z[channel]={z1,z2};
        for(float& x:result[channel])x=a::mul(x,staged.postScale[channel]);
        if(!finiteRange(result[channel]))return false;
    }
    a::stereo32(result[0].data(),result[1].data(),staged.outputGain);
    if(!finiteRange(result[0])||!finiteRange(result[1])||!finiteGain(staged.outputGain))return false;
    state=staged;std::memcpy(left,result[0].data(),sizeof(result[0]));
    std::memcpy(right,result[1].data(),sizeof(result[1]));return true;
}
bool readRing32(const float* ring,std::uint32_t capacity,std::int32_t& head,float* output) noexcept {
    if(!ringAdmission(ring,capacity,head,output))return false;
    const auto first=std::min(blockSize,capacity-std::uint32_t(head)),second=blockSize-first;
    std::memcpy(output,ring+head,first*sizeof(float));
    std::memcpy(output+first,ring,second*sizeof(float));
    head=std::int32_t(second?second:std::uint32_t(head)+blockSize);return true;
}
bool writeRing32(float* ring,std::uint32_t capacity,std::int32_t& head,const float* input) noexcept {
    if(!ringAdmission(ring,capacity,head,input))return false;
    const auto first=std::min(blockSize,capacity-std::uint32_t(head)),second=blockSize-first;
    std::memcpy(ring+head,input,first*sizeof(float));
    std::memcpy(ring,input+first,second*sizeof(float));
    head=std::int32_t(second?second:std::uint32_t(head)+blockSize);return true;
}
} // namespace reloaded::dsp::experimental::mac_room_v1
