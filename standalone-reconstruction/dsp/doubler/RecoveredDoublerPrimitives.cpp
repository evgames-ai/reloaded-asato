#include "RecoveredDoublerPrimitives.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/ExperimentalMacDoublerPost.hpp"
#endif
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::doubler {
namespace {
std::int32_t signedBits(std::uint32_t u) noexcept {std::int32_t i;std::memcpy(&i,&u,4);return i;}
}
void initialiseDoublerRandom(DoublerRandomRange& s) noexcept {
    constexpr std::array<std::uint8_t,16> key{0xc2,0x39,0xab,0x73,0x84,0xa9,0x12,0xbd,0x23,0xfc,0x8d,0x57,0xa5,0xdc,0x2f,0x5d};
    s.lower=0;s.upper=1;
    for(unsigned i=0;i<256;++i)s.random.permutation[i]=static_cast<std::uint8_t>(i);
    unsigned j=0;
    for(unsigned i=0;i<256;++i){j=(j+key[i&15]+s.random.permutation[i])&255;std::swap(s.random.permutation[i],s.random.permutation[j]);}
    s.random.i=0;s.random.j=0;s.opaque110=1;
}
std::uint32_t nextDoublerRandom(DoublerRandomState& s) noexcept {
    std::uint32_t value=0;
    for(unsigned k=0;k<4;++k){s.i=(s.i+1)&255;s.j=(s.j+s.permutation[s.i])&255;
        std::swap(s.permutation[s.i],s.permutation[s.j]);
        value=(value<<8)|s.permutation[(s.permutation[s.i]+s.permutation[s.j])&255];
    }
    return value;
}
float nextDoublerRandom(DoublerRandomRange& s) noexcept {
    const auto value=nextDoublerRandom(s.random);
    const float fraction=static_cast<float>(value&0xffffff00u)*2.3283064e-10f;
    return (s.upper-s.lower)*fraction+s.lower;
}
void writeDoublerAdaptiveBlock32(DoublerAdaptiveDelay& s,const float* input) noexcept {
    s.blockIndex=static_cast<std::int8_t>(s.writeIndex>>5);
    std::memcpy(s.samples+s.writeIndex,input,128);
    int first=-1,period=-1,counter=s.periodCounter;float previous=s.previousSample;
    for(int i=0;i<32;++i){const float x=input[i];
        const bool down=x<0.0f&&previous>=0.0f,up=x>0.0f&&previous<=0.0f;
        if(first<0&&down)first=i;
        counter=up?0:signedBits(static_cast<std::uint32_t>(counter)+1u);
        if(period<0&&down)period=counter;
        previous=x;
    }
    s.previousSample=previous;s.periodCounter=counter;
    if(first<0){s.crossingOffsets[s.blockIndex]=s.carriedBlock;s.periods[s.blockIndex]=100;}
    else{s.carriedBlock=static_cast<std::int8_t>(-s.blockIndex);s.crossingOffsets[s.blockIndex]=static_cast<std::int8_t>(first);s.periods[s.blockIndex]=period;}
}
std::int32_t selectDoublerReferencePeriod(DoublerAdaptiveDelay& s,std::int32_t& period) noexcept {
    const int anchor=s.searchAnchor,anchorBlock=anchor>>5,difference=static_cast<int>(s.blockIndex)-anchorBlock;
    int window=(difference+101)%100;window=std::min(window,std::min(7,std::max((s.searchWidth>>5)-1,0)));
    const int flag=s.crossingOffsets[anchorBlock];
    const bool eligible=flag<0?((anchorBlock-flag+100)%100+(difference+100)%100<100):flag<32;
    const int candidate=flag<=0?-flag:anchorBlock;
    int best=anchorBlock,bestPeriod=1;
    if((anchorBlock-candidate+100)%100<16&&s.periods[candidate]>=0&&eligible){best=candidate;bestPeriod=s.periods[candidate];}
    for(int b=anchorBlock+1;b<anchorBlock+window;++b){const int idx=b%100;
        if(s.periods[idx]>bestPeriod&&static_cast<std::uint8_t>(s.crossingOffsets[idx])<32){best=idx;bestPeriod=s.periods[idx];}
    }
    const int crossing=best*32+std::max(static_cast<int>(s.crossingOffsets[best]),0);
    s.previousCandidate=best;period=s.periods[best];
    if(anchor<crossing){int d=crossing-anchor;if(anchor-crossing+3200<=d)d-=3200;return d;}
    int d=crossing-anchor+3200;if(anchor-crossing<d)d=crossing-anchor;return d;
}
std::int32_t matchDoublerPeriod(DoublerAdaptiveDelay& s,std::int32_t period,std::int32_t offset,float lower,float upper) noexcept {
    if(offset==-10000)offset=static_cast<int>(static_cast<float>(s.fadeLength)*0.5f);
    const int middle=offset-s.searchWidth;
    const int upperOffset=std::min(std::min(offset,31),((static_cast<int>(s.samplesPerMillisecond*upper)+6400+middle)&~31)-6369);
    const int lowerOffset=std::max(((middle-static_cast<int>(s.samplesPerMillisecond*lower)+6400)&~31)-6400,std::max(offset,0)-3168);
    const int endSample=(s.writeIndex+3200+upperOffset)%3200,endBlock=endSample>>5;
    const int startSample=(s.writeIndex+3200+lowerOffset)%3200,startBlock=startSample>>5;
    const int fallback=std::max(std::min(middle,upperOffset),lowerOffset);
    const int fallbackSample=(s.writeIndex+3200+fallback)%3200;
    int best=fallbackSample>>5,bestDistance=2000;
    const int flag=s.crossingOffsets[startBlock];
    const int adjust=flag>(startSample%32)&&flag<32?1:0;
    const int endAdjust=s.crossingOffsets[endBlock]<(endSample%32)?1:0;
    const int start=(startBlock-(endBlock==startBlock?endAdjust:1)*adjust+101)%100;
    const int count=(((endBlock+99+endAdjust)%100-start)+100)%100+1;
    for(int j=0;j<count;++j){const int b=(j+start)%100;
        const auto delta=static_cast<std::uint32_t>(s.periods[b])-static_cast<std::uint32_t>(period);
        const std::uint32_t mask=0u-(delta>>31);
        const int d=signedBits((delta^mask)-mask);
        if(d<bestDistance&&b!=s.previousCandidate&&static_cast<std::uint8_t>(s.crossingOffsets[b])<32){best=b;bestDistance=d;}
    }
    if(bestDistance<2000)return (static_cast<int>(s.crossingOffsets[best])+(best+100)*32-offset)%3200;
    return (fallbackSample-offset+3200)%3200;
}
void readDoublerAdaptiveBlock32(DoublerAdaptiveDelay& s,float* output,DoublerArithmeticProfile profile) noexcept {
    if(!validDoublerArithmeticProfile(profile))return;
    const int start=(s.writeIndex-s.delaySamples+3200)%3200;
    const int first=std::min(3200-start,32);
    std::memcpy(output,s.samples+start,first*4);
    if(first<32)std::memcpy(output+first,s.samples,(32-first)*4);
    if(s.fading){const bool beginning=s.fadePosition==0;
        if(beginning){s.previousDelaySamples=s.delaySamples;s.activeMilliseconds=s.targetMilliseconds;s.delaySamples=static_cast<int>(s.targetMilliseconds*s.samplesPerMillisecond);}
        const int count=std::min(std::max(s.fadeLength-s.fadePosition,1),32);
        const int alternate=beginning?s.delaySamples:s.previousDelaySamples;
        const float initial=static_cast<float>(beginning),sign=1.0f-initial*2.0f;
        for(int i=0;i<count;++i){const int index=(s.writeIndex+3200+i-alternate)%3200;
#if defined(__APPLE__) && defined(__aarch64__)
            if(profile==DoublerArithmeticProfile::experimentalMacPost) {
                const float gain=mac_post::crossfadeCoefficient(s.fadePosition,s.fadeReciprocal,beginning);
                output[i]=mac_post::blend(gain,output[i],s.samples[index]);++s.fadePosition;
            } else
#endif
        {
            float gain=std::clamp(static_cast<float>(s.fadePosition)*s.fadeReciprocal,0.0f,1.0f);
            gain=gain*sign+initial;
            output[i]=(1.0f-gain)*s.samples[index]+gain*output[i];++s.fadePosition;
            }
        }
        if(s.fadeLength<=s.fadePosition){s.fadePosition=0;s.fading=0;}
    }
}
} // namespace reloaded::dsp::doubler
