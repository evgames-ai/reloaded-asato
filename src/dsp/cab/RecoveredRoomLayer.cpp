#include "RecoveredRoomLayer.hpp"
#include "../compressor/RecoveredCompFilters.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
void stereoGain(float* l,float* r,GainState& s)noexcept{
    std::array<float,32> envelope;renderGainBlock32(envelope.data(),s);
    for(unsigned i=0;i<32;++i){l[i]=envelope[i]*l[i];r[i]=envelope[i]*r[i];}
}
void filter(float* samples,RecoveredFilterState& s)noexcept{
    const auto& c=s.coefficients;
    compressor::Biquad32State b{c.b0,c.b1,c.b2,c.a1,c.a2,s.history[0],s.history[1]};
    compressor::processCompBiquadBlock32(samples,b);s.history[0]=b.z1;s.history[1]=b.z2;
    for(unsigned i=0;i<32;++i)samples[i]=s.postScale*samples[i];
}
}
void resetRoomNetworkHistories(RoomNetworkState& s)noexcept{
    s.predelay.ring.fill(0.f);for(auto& d:s.diffusers)d.ring.fill(0.f);
    s.early.ringLeft.fill(0.f);s.early.ringRight.fill(0.f);s.fdn.ring.fill(0.f);
    for(auto& d:s.fdn.modulated){d.ring.fill(0.f);d.writeIndex=0;}
    for(auto& d:s.fdn.damping)d.previousInput=d.previousIntermediate=d.previousOutput=0.f;
    for(unsigned i=0;i<8;++i){auto& g=s.fdn.gains[i];
        GainState v{g.current,g.target,g.remainingSamples};g.sampleRate=48000.f;
        setGainTarget(v,{g.sampleRate,g.smoothingMilliseconds},s.fdn.gainTargets[i]);
        g.current=g.target=v.target;g.remainingSamples=0.f;}
}
void requestRoomLayerActive(RoomLayerState& s,bool value)noexcept{
    if(s.pending){
        if(s.current!=s.requested){s.current=s.requested;setGainTarget(s.current?s.wetMaster:s.dryMaster,s.bypassTiming,1.f);}
        s.pending=0;
    }
    const unsigned next=value?1u:0u;
    if(s.requested!=next){s.requested=next;
        if(!next&&s.current==1)setGainTarget(s.wetMaster,s.bypassTiming,0.f);
        if(next&&s.current==0)setGainTarget(s.dryMaster,s.bypassTiming,0.f);
        s.pending=1;
    }
    if(next>s.previousActive)resetRoomNetworkHistories(s.network);
    s.previousActive=next;
}
void processRoomLayerBlock32(float* left,float* right,RoomLayerState& s)noexcept{
    std::array<float,32> dryL,dryR,wetL,wetR;
    std::memcpy(dryL.data(),left,128);std::memcpy(dryR.data(),right,128);
    std::memcpy(wetL.data(),left,128);std::memcpy(wetR.data(),right,128);
    auto* delayedL=s.delayedBranch?wetL.data():dryL.data();
    auto* delayedR=s.delayedBranch?wetR.data():dryR.data();
    for(unsigned i=0;i<32;++i){
        const auto read=(s.writeIndex-s.delay)&127u;
        s.alignment[0][s.writeIndex]=delayedL[i];s.alignment[1][s.writeIndex]=delayedR[i];
        delayedL[i]=s.alignment[0][read];delayedR[i]=s.alignment[1][read];s.writeIndex=(s.writeIndex+1u)&127u;
    }
    if(s.current==0){processGainBlock32(dryL.data(),s.dryPan[0]);processGainBlock32(dryR.data(),s.dryPan[1]);}
    if(s.current==1){
        processGainBlock32(wetL.data(),s.wetInput[0]);processGainBlock32(wetR.data(),s.wetInput[1]);
        std::array<float,32> outputL,outputR;
        processRoomNetworkBlock32(wetL.data(),wetR.data(),outputL.data(),outputR.data(),s.network);
        wetL=outputL;wetR=outputR;
        filter(wetL.data(),s.secondFilter[0]);filter(wetR.data(),s.secondFilter[1]);
        stereoGain(wetL.data(),wetR.data(),s.secondOutput);
        filter(wetL.data(),s.firstFilter[0]);filter(wetR.data(),s.firstFilter[1]);
        stereoGain(wetL.data(),wetR.data(),s.firstOutput);
    }
    stereoGain(dryL.data(),dryR.data(),s.dryMaster);stereoGain(wetL.data(),wetR.data(),s.wetMaster);
    for(unsigned i=0;i<32;++i){left[i]=dryL[i]+wetL[i];right[i]=dryR[i]+wetR[i];}
    if(s.current==0&&s.requested==1&&
       (std::fabs(s.dryMaster.target-s.dryMaster.current)<=1.e-5f||s.dryMaster.remainingSamples<=0.f)){
        s.current=1;s.pending=0;setGainTarget(s.wetMaster,s.bypassTiming,1.f);
    }
    if(s.current==1&&s.requested==0&&
       (std::fabs(s.wetMaster.target-s.wetMaster.current)<=1.e-5f||s.wetMaster.remainingSamples<=0.f)){
        s.current=0;s.pending=0;setGainTarget(s.dryMaster,s.bypassTiming,1.f);
    }
}
} // namespace reloaded::dsp::cab
