#include "RecoveredCustomCab.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
bool validSelections(const CabRoomParameters& p) noexcept {
    for(const auto& mic:p.stock.mic)for(auto index:mic.microphone)
        if(index>customMicrophone)return false;
    return true;
}
CabRoomParameters stockControls(const CustomCabState& s,const CabRoomParameters& p) noexcept {
    auto result=p;
    // The source CustomIR flag is independent of current/requested stock mic.
    // Keep the last stock choice while the custom flag is enabled.
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)
        if(result.stock.mic[side].microphone[c]==customMicrophone)
            result.stock.mic[side].microphone[c]=s.core.parameters.stock.mic[side].microphone[c];
    return result;
}
void updateImpulses(CustomCabState& s) noexcept {
    // Stock and custom branches of60ed30. A pending stock switch remains live
    // when CustomIR is selected;613240 does not cancel it on index10.
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)for(unsigned ch=0;ch<2;++ch){
        auto& ir=s.core.stock.impulses[side][c][ch];
        auto& m=s.core.stock.mix.microphones[side].cabinets[c];
        auto& f=m.convolution[ch];auto& g=m.loaderGain[ch];
        if(ir.changePending&&g.current==0.f){
            ir.microphone=ir.requestedMicrophone;ir.dirty=true;ir.changePending=false;
            setGainTarget(g,{48000.f,25.f},1.f);f.history.fill(0.f);f.index=0;
        }
        if(!ir.dirty)continue;
        if(s.selectedCustom[side][c]){
            renderCustomImpulse(s.impulses[side][c].forward,f.reversedImpulse);
            ir.dirty=false;ir.morph.position=ir.morph.targetPosition;ir.morph.distance=ir.morph.targetDistance;
            ir.morph.positionIncrement=ir.morph.distanceIncrement=0.f;ir.morph.remainingUpdates=0;
        }else ir.dirty=renderStockImpulse(Cabinet(c),ir.microphone,ir.morph,f.reversedImpulse);
    }
}
void stereoGain(float* l,float* r,GainState& s) noexcept {
    std::array<float,32> envelope;renderGainBlock32(envelope.data(),s);
    for(unsigned i=0;i<32;++i){l[i]=envelope[i]*l[i];r[i]=envelope[i]*r[i];}
}
void channelWithSend(float* l,float* r,std::array<std::array<float,32>,3>& sends,CabinetChannelState& s) noexcept {
    std::array<std::array<float,32>,3> left,right;
    for(unsigned c=0;c<3;++c){std::memcpy(left[c].data(),l,128);std::memcpy(right[c].data(),r,128);}
    const unsigned current=s.currentCabinet;
    processMicBlock32(left[current].data(),right[current].data(),sends[current].data(),s.cabinets[current]);
    for(unsigned c=0;c<3;++c)stereoGain(left[c].data(),right[c].data(),s.cabinetGain[c]);
    for(unsigned i=0;i<32;++i){
        l[i]=0.f+left[0][i];l[i]=l[i]+left[1][i];l[i]=l[i]+left[2][i];
        r[i]=0.f+right[0][i];r[i]=r[i]+right[1][i];r[i]=r[i]+right[2][i];
    }
    if(s.currentCabinet!=s.requestedCabinet){const auto& old=s.cabinetGain[s.currentCabinet];
        if(std::fabs(old.target-old.current)<=1.e-5f||old.remainingSamples<=0.f){
            s.currentCabinet=s.requestedCabinet;s.transitionPending=0;
            setGainTarget(s.cabinetGain[s.currentCabinet],s.selectionTiming,1.f);
        }
    }
}
}
void renderCustomImpulse(const std::array<float,impulseLength>& forward,
                         std::array<float,impulseLength>& reversed) noexcept {
    for(unsigned i=0;i<impulseLength;++i)
        std::memcpy(&reversed[i],&forward[impulseLength-1-i],sizeof(float));
}
bool prepareCustomCab48k(CustomCabState& s,const CabRoomParameters& p) noexcept {
    if(!validSelections(p))return false;
    auto stock=p;
    for(unsigned side=0;side<2;++side)for(auto& index:stock.stock.mic[side].microphone)
        if(index==customMicrophone)index=0;
    if(!prepareCabRoom48k(s.core,stock))return false;
    for(auto& side:s.impulses)for(auto& payload:side)payload=CustomIRPayload{};
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c){
        s.selectedCustom[side][c]=p.stock.mic[side].microphone[c]==customMicrophone;
        if(s.selectedCustom[side][c])for(auto& ir:s.core.stock.impulses[side][c])ir.dirty=true;
    }
    s.parameters=p;s.prepared=true;updateImpulses(s);return true;
}
bool setCustomCabParameters(CustomCabState& s,const CabRoomParameters& p) noexcept {
    if(!s.prepared||!validSelections(p))return false;
    const auto oldStock=s.core.parameters;
    const auto nextStock=stockControls(s,p);
    if(!setCabRoomParameters(s.core,nextStock))return false;
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c){
        const auto next=p.stock.mic[side].microphone[c];
        if(next==s.parameters.stock.mic[side].microphone[c])continue;
        s.selectedCustom[side][c]=next==customMicrophone;
        for(unsigned ch=0;ch<2;++ch){auto& ir=s.core.stock.impulses[side][c][ch];
            if(next==customMicrophone)ir.dirty=true;
            else if(oldStock.stock.mic[side].microphone[c]==next){
                // Custom10→the previous stock index still invokes613240.
                ir.requestedMicrophone=next;ir.changePending=true;
                setGainTarget(s.core.stock.mix.microphones[side].cabinets[c].loaderGain[ch],{48000.f,25.f},0.f);
            }
        }
    }
    s.parameters=p;return true;
}
bool setCustomCabImpulse(CustomCabState& s,unsigned id,const std::array<float,impulseLength>& forward) noexcept {
    if(!s.prepared||id>=6)return false;
    for(float v:forward)if(!std::isfinite(v))return false;
    const unsigned side=id/3,c=id%3;
    auto& payload=s.impulses[side][c];std::memcpy(payload.forward.data(),forward.data(),sizeof(forward));payload.available=true;
    for(auto& ir:s.core.stock.impulses[side][c])ir.dirty=true;
    return true;
}
void processCustomCabBlock32(float* l,float* r,CustomCabState& s) noexcept {
    if(!s.prepared)return;
    updateImpulses(s);auto& core=s.core;auto& mix=core.stock.mix;
    // Source610f20 mix, kept private so the qualified stock/Room APIs remain
    // stable. The CustomIR path changes coefficients and loader state only.
    std::array<float,32> dryL,dryR,leftL,leftR,rightL,rightR;
    std::memcpy(dryL.data(),l,128);std::memcpy(dryR.data(),r,128);
    std::memcpy(leftL.data(),l,128);std::memcpy(leftR.data(),r,128);
    std::memcpy(rightL.data(),l,128);std::memcpy(rightR.data(),r,128);
    stereoGain(dryL.data(),dryR.data(),mix.dryMaster);
    stereoGain(leftL.data(),leftR.data(),mix.activity[0]);stereoGain(rightL.data(),rightR.data(),mix.activity[1]);
    channelWithSend(leftL.data(),leftR.data(),core.sends[0],mix.microphones[0]);
    channelWithSend(rightL.data(),rightR.data(),core.sends[1],mix.microphones[1]);
    ++core.switchBlocks;
    if(float(core.switchBlocks)>150.f){core.roomCabinet=unsigned(core.parameters.stock.cabinet);core.roomSwitchTiming.smoothingMilliseconds=50.f;
        setGainTarget(core.roomCabSwitch,core.roomSwitchTiming,1.f);}
    auto roomL=core.sends[0][core.roomCabinet],roomR=core.sends[1][core.roomCabinet];
    stereoGain(roomL.data(),roomR.data(),core.roomCabSwitch);processRoomLayerBlock32(roomL.data(),roomR.data(),core.room);
    for(unsigned i=0;i<32;++i){l[i]=(rightL[i]+leftL[i])+roomL[i];r[i]=(rightR[i]+leftR[i])+roomR[i];}
    stereoGain(l,r,mix.normalization);stereoGain(l,r,mix.wetMaster);
    for(unsigned i=0;i<32;++i){l[i]=dryL[i]+l[i];r[i]=dryR[i]+r[i];}
}
} // namespace reloaded::dsp::cab
