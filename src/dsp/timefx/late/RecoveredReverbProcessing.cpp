#include "RecoveredReverbProcessing.hpp"
#include "RecoveredLatePreparation.hpp"
#include "../RecoveredEarlyReflections.hpp"
#include "../tape/RecoveredTapePrimitives.hpp"
#include "../../RecoveredGain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::late {
namespace {
using Block=std::array<float,32>;
template<class T>T& at(std::uint8_t* p,std::size_t offset) noexcept {return *reinterpret_cast<T*>(p+offset);}
template<class T>T& at(std::uint8_t* p) noexcept {return *reinterpret_cast<T*>(p);}
void gain(float* l,float* r,LateSourceGain20& g) noexcept {
    Block values;GainState s{g.current,g.target,g.remaining};renderGainBlock32(values.data(),s);
    for(unsigned i=0;i<32;++i){l[i]=values[i]*l[i];r[i]=values[i]*r[i];}
    g.current=s.current;g.target=s.target;g.remaining=s.remainingSamples;
}
void target(LateSourceGain20& g,float value) noexcept {GainState s{g.current,g.target,g.remaining};setGainTarget(s,{g.sampleRate,g.milliseconds},value);g.current=s.current;g.target=s.target;g.remaining=s.remainingSamples;}
void snap(LateSourceGain20& g) noexcept {g.current=g.target;g.remaining=0;}
void scale(float* audio,float value) noexcept {for(unsigned i=0;i<32;++i)audio[i]=value*audio[i];}
void filter(float* audio,LateFilter& s) noexcept {processLateFilterBlock32(audio,s);scale(audio,s.scale);}
void filterPair(float* l,float* r,std::uint8_t* state,unsigned offset,unsigned outputScale) noexcept {
    filter(l,at<LateFilter>(state,offset));scale(l,at<float>(state,outputScale));
    filter(r,at<LateFilter>(state,offset+60));scale(r,at<float>(state,outputScale));
}
void delayPair(float* l,float* r,std::uint8_t* p,unsigned latency,unsigned write,unsigned rings) noexcept {
    auto& index=at<std::uint32_t>(p,write);const auto delay=at<std::uint32_t>(p,latency);
    auto* ringL=reinterpret_cast<float*>(p+rings);auto* ringR=ringL+128;
    for(unsigned i=0;i<32;++i){ringL[index]=l[i];const auto read=(index-delay)&127u;ringR[index]=r[i];l[i]=ringL[read];r[i]=ringR[read];index=(index+1)&127u;}
}
void resetAlgorithmB(std::uint8_t* selection) noexcept {
    auto* p=selection+0x33ae0;resetLateNetworkB(at<LateNetworkBState>(p,0x140));
    for(unsigned base:{0x2d178u,0x2d238u})for(unsigned j=0;j<2;++j)at<LateFilter>(p,base+j*60).history.fill(0);
    snap(at<LateSourceGain20>(selection,0x60d9c));snap(at<LateSourceGain20>(selection,0x60db0));std::memset(selection+0x60dcc,0,0x400);
}
}
void resetReverbAlgorithmA(std::uint8_t* p,ReverbProcessingProfile profile) noexcept {
    auto& network=at<LateNetworkAState>(p,0x440);
    // The Mac control callbacks already prepared the shelves for the current settings.
    if(profile==ReverbProcessingProfile::experimentalMacPrimitives)
        resetLateNetworkAHistory(network);
    else
        resetLateNetworkA(network);
    for(unsigned base:{0x80u,0x140u,0x200u})for(unsigned j=0;j<2;++j)at<LateFilter>(p,base+j*60).history.fill(0);
    snap(at<LateSourceGain20>(p,0x332ac));snap(at<LateSourceGain20>(p,0x332c0));std::memset(p+0x332dc,0,0x400);
}
void bindReverbProcessingStorage(ReverbProcessingState& state) noexcept {
    bindLateNetworkAStorage(at<LateNetworkAStorage>(state.bytes.data(),0xad0));
    bindLateNetworkBStorage(at<LateNetworkBStorage>(state.bytes.data(),0x34070));
}
void setRecoveredReverbMode(std::uint8_t* p,float mode,ReverbProcessingProfile profile) noexcept {
    const auto value=static_cast<std::int32_t>(std::round(mode));at<std::int32_t>(p,0x92e10)=value;
    auto& current=at<std::int32_t>(p,0x6180c);auto& desired=at<std::int32_t>(p,0x61808);auto& pending=at<std::uint8_t>(p,0x61810);
    auto& ga=at<LateSourceGain20>(p,0x617e0);auto& gb=at<LateSourceGain20>(p,0x617f4);
    if(pending){if(current==0&&desired==1){current=1;resetReverbAlgorithmA(p+0x850,profile);target(gb,1);}
        if(current==1&&desired==0){current=0;resetAlgorithmB(p+0x610);target(ga,1);}pending=0;}
    const auto next=value>0?1:0;if(desired!=next){desired=next;if(next==0&&current==1)target(gb,0);if(desired==1&&current==0)target(ga,0);pending=1;}
}
void processReverbAlgorithmABlock32(float* left,float* right,std::uint8_t* p) noexcept {
    Block dryL,dryR,wetL,wetR;std::copy_n(left,32,dryL.data());std::copy_n(right,32,dryR.data());
    delayPair(dryL.data(),dryR.data(),p,0x332d4,0x332d8,0x332dc);
    processLateNetworkABlock32(wetL.data(),wetR.data(),left,right,at<LateNetworkAState>(p,0x440));
    std::copy_n(wetL.data(),32,left);std::copy_n(wetR.data(),32,right);
    filterPair(left,right,p,0x200,0x278);
    // Complete0x14058ed60, passed p+0x40 by the source.
    filterPair(left,right,p,0x140,0x1b8);filterPair(left,right,p,0x80,0xf8);
    gain(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x332ac));gain(left,right,at<LateSourceGain20>(p,0x332c0));
    for(unsigned i=0;i<32;++i){left[i]=dryL[i]+left[i];right[i]=dryR[i]+right[i];}
}
void processReverbAlgorithmBBlock32(float* left,float* right,std::uint8_t* p) noexcept {
    filterPair(left,right,p,0x2d238,0x2d2b0);filterPair(left,right,p,0x2d178,0x2d1f0);
    Block mono;
    for(unsigned i=0;i<32;++i){mono[i]=left[i]*.5f+0.0f;mono[i]=right[i]*.5f+mono[i];}
    processLateNetworkBBlock32(left,right,mono.data(),at<LateNetworkBState>(p,0x140));
}
void processReverbLateSelectionBlock32(float* left,float* right,std::uint8_t* p) noexcept {
    Block aL,aR,bL,bR;std::copy_n(left,32,aL.data());std::copy_n(right,32,aR.data());bL=aL;bR=aR;
    const auto delayed=at<std::uint32_t>(p,0x6120c);
    delayPair(delayed==0?aL.data():bL.data(),delayed==0?aR.data():bR.data(),p,0x61208,0x61210,0x61214);
    auto& current=at<std::int32_t>(p,0x611fc);const auto desired=at<std::int32_t>(p,0x611f8);
    if(current==0)processReverbAlgorithmABlock32(aL.data(),aR.data(),p+0x240);
    if(current==1){bR=bL;Block dryL=bL,dryR=bL;delayPair(dryL.data(),dryR.data(),p,0x60dc4,0x60dc8,0x60dcc);
        processReverbAlgorithmBBlock32(bL.data(),bR.data(),p+0x33ae0);
        gain(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x60d9c));gain(bL.data(),bR.data(),at<LateSourceGain20>(p,0x60db0));
        for(unsigned i=0;i<32;++i){bL[i]=dryL[i]+bL[i];bR[i]=dryR[i]+bR[i];}}
    auto& ga=at<LateSourceGain20>(p,0x611d0);auto& gb=at<LateSourceGain20>(p,0x611e4);
    gain(aL.data(),aR.data(),ga);gain(bL.data(),bR.data(),gb);
    for(unsigned i=0;i<32;++i){left[i]=aL[i]+bL[i];right[i]=aR[i]+bR[i];}
    if(current==0&&desired==1&&(std::fabs(ga.target-ga.current)<=1e-5f||ga.remaining<=0.0f)){
        current=1;at<std::uint8_t>(p,0x61200)=0;
        resetReverbAlgorithmA(p+0x240,ReverbProcessingProfile::windowsPe);target(gb,1.0f);}
    if(current==1&&desired==0&&(std::fabs(gb.target-gb.current)<=1e-5f||gb.remaining<=0.0f)){
        current=0;at<std::uint8_t>(p,0x61200)=0;resetAlgorithmB(p);target(ga,1.0f);}
}
void processRecoveredReverbBlock32(float* left,float* right,ReverbProcessingState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto* p=state.bytes.data();Block originalL,originalR,dryL,dryR,earlyL,earlyR;
    std::copy_n(left,32,originalL.data());std::copy_n(right,32,originalR.data());gain(left,right,at<LateSourceGain20>(p,0x92408));
    std::copy_n(left,32,dryL.data());std::copy_n(right,32,dryR.data());
    auto& index=at<std::uint32_t>(p,0x9244c);const auto latency=at<std::uint32_t>(p,0x92448);
    auto* dryRingL=reinterpret_cast<float*>(p+0x92450);auto* dryRingR=dryRingL+128;auto* originalRingL=dryRingR+128;auto* originalRingR=originalRingL+128;
    for(unsigned i=0;i<32;++i){const auto write=index;const auto read=(write-latency)&127u;
        originalRingL[write]=originalL[i];originalRingR[write]=originalR[i];dryRingL[write]=dryL[i];dryRingR[write]=dryR[i];
        originalL[i]=originalRingL[read];originalR[i]=originalRingR[read];dryL[i]=dryRingL[read];dryR[i]=dryRingR[read];index=(index+1)&127u;}
    processEarlyReflectionsBlock32(left,right,at<EarlyReflectionsState>(p,0x61ea0));
    std::copy_n(left,32,earlyL.data());std::copy_n(right,32,earlyR.data());delayPair(earlyL.data(),earlyR.data(),p,0x61a94,0x61a98,0x61a9c);
    processReverbLateSelectionBlock32(left,right,p+0x450);gain(earlyL.data(),earlyR.data(),at<LateSourceGain20>(p,0x61a6c));gain(left,right,at<LateSourceGain20>(p,0x61a80));
    for(unsigned i=0;i<32;++i){left[i]=earlyL[i]+left[i];right[i]=earlyR[i]+right[i];}
    tape::processTapeStereoBandBlock32(left,right,at<tape::TapeStereoBand>(p,0x228));tape::processTapeStereoBandBlock32(left,right,at<tape::TapeStereoBand>(p,0x40));
    gain(originalL.data(),originalR.data(),at<LateSourceGain20>(p,0x923f4));gain(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x92420));gain(left,right,at<LateSourceGain20>(p,0x92434));
    for(unsigned i=0;i<32;++i){left[i]=dryL[i]+left[i];right[i]=dryR[i]+right[i];left[i]=left[i]+originalL[i];right[i]=right[i]+originalR[i];}
}
} // namespace reloaded::dsp::timefx::late
