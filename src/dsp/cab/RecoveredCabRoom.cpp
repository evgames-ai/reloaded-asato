#include "RecoveredCabRoom.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
void stereoGain(float* l,float* r,GainState& s)noexcept{
    std::array<float,32> envelope;renderGainBlock32(envelope.data(),s);
    for(unsigned i=0;i<32;++i){l[i]=envelope[i]*l[i];r[i]=envelope[i]*r[i];}
}
bool validRoom(const CabRoomParameters& p)noexcept{
    for(const auto& v:p.room)if(!std::isfinite(v.levelDecibels)||v.levelDecibels< -40.f||v.levelDecibels>6.f)return false;
    return true;
}
void updateImpulses(StockCabState& s)noexcept{
    // Same recovered stock update as60ed30; private copy leaves the already
    // integrated stock-only API stable during Room qualification.
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)for(unsigned ch=0;ch<2;++ch){
        auto& ir=s.impulses[side][c][ch];auto& mic=s.mix.microphones[side].cabinets[c];
        auto& f=mic.convolution[ch];auto& g=mic.loaderGain[ch];
        if(ir.changePending&&g.current==0.f){ir.microphone=ir.requestedMicrophone;ir.dirty=true;ir.changePending=false;
            setGainTarget(g,{48000.f,25.f},1.f);f.history.fill(0.f);f.index=0;}
        if(ir.dirty)ir.dirty=renderStockImpulse(Cabinet(c),ir.microphone,ir.morph,f.reversedImpulse);
    }
}
void channelWithSend(float* l,float* r,std::array<std::array<float,32>,3>& sends,CabinetChannelState& s)noexcept{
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
            s.currentCabinet=s.requestedCabinet;s.transitionPending=0;setGainTarget(s.cabinetGain[s.currentCabinet],s.selectionTiming,1.f);}
    }
}
void prepareLayer(RoomLayerState& s,const CabRoomParameters& p)noexcept{
    std::memset(&s,0,sizeof(s));initializeRoomNetwork(s.network);
    RoomNetworkParameters n;
    // Constants actually applied by60c430 and its type lookup cdd780[1].
    n.fdn.decaySeconds=.5f;n.fdn.lowFrequency=100.f;n.fdn.lowDecayDecibels=-15.f;
    n.fdn.highFrequency=4000.f;n.fdn.highDecayDecibels=-20.f;
    n.fdn.modulationRate=1.3f;n.fdn.modulationDepth=2.f;
    n.diffusion=.1f;n.earlyFeedback=.5f;
    s.network.earlyGain=1.f;s.network.lateGain=(1.f-.7f)*2.f;
    prepareRoomNetwork(s.network,n);
    s.inputTiming={48000.f,10.f};s.bypassTiming={48000.f,50.f};
    for(unsigned i=0;i<2;++i){
        s.firstFilter[i]=RecoveredFilterState{};s.secondFilter[i]=RecoveredFilterState{};
        setRecoveredFilter(s.firstFilter[i],RecoveredFilterType::lowpassFirst,1000.f,.5f,1.f,1.f);
        setRecoveredFilter(s.secondFilter[i],RecoveredFilterType::lowpassFirst,1000.f,.5f,1.f,1.f);
        const float value=p.room[i].active?amps::pow10ForAudio(p.room[i].levelDecibels*.05f):0.f;
        s.wetInput[i]={value,value,0.f};s.dryPan[i]={0.f,0.f,0.f};
    }
    s.firstOutput=s.secondOutput={1.f,1.f,0.f};
    const unsigned active=p.room[0].active||p.room[1].active?1u:0u;
    s.requested=s.current=s.previousActive=active;s.pending=0;
    const float wet=active?1.f:0.f,dry=active?0.f:1.f;
    s.wetMaster={wet,wet,0.f};s.dryMaster={dry,dry,0.f};
}
}
bool prepareCabRoom48k(CabRoomState& s,const CabRoomParameters& p)noexcept{
    if(!validRoom(p)||!prepareStockCab48k(s.stock,p.stock))return false;
    prepareLayer(s.room,p);for(auto& side:s.sends)for(auto& cab:side)cab.fill(0.f);
    s.roomCabSwitch={0.f,0.f,0.f};s.roomSwitchTiming={48000.f,50.f};
    s.roomCabinet=unsigned(p.stock.cabinet);s.switchBlocks=0;s.parameters=p;s.prepared=true;return true;
}
bool setCabRoomParameters(CabRoomState& s,const CabRoomParameters& p)noexcept{
    if(!s.prepared||!validRoom(p)||!setStockCabParameters(s.stock,p.stock))return false;
    if(p.stock.cabinet!=s.parameters.stock.cabinet&&unsigned(p.stock.cabinet)!=s.roomCabinet){
        s.roomSwitchTiming.smoothingMilliseconds=10.f;setGainTarget(s.roomCabSwitch,s.roomSwitchTiming,0.f);s.switchBlocks=0;
    }
    bool changed=false;
    for(unsigned i=0;i<2;++i)if(p.room[i].active!=s.parameters.room[i].active||p.room[i].levelDecibels!=s.parameters.room[i].levelDecibels){
        const float target=p.room[i].active?amps::pow10ForAudio(p.room[i].levelDecibels*.05f):0.f;
        setGainTarget(s.room.wetInput[i],s.room.inputTiming,target);changed=true;
    }
    if(changed)requestRoomLayerActive(s.room,p.room[0].active||p.room[1].active);
    s.parameters=p;return true;
}
void processCabRoomBlock32(float* l,float* r,CabRoomState& s)noexcept{
    if(!s.prepared)return;
    updateImpulses(s.stock);auto& mix=s.stock.mix;
    std::array<float,32> dryL,dryR,leftL,leftR,rightL,rightR;
    std::memcpy(dryL.data(),l,128);std::memcpy(dryR.data(),r,128);
    std::memcpy(leftL.data(),l,128);std::memcpy(leftR.data(),r,128);
    std::memcpy(rightL.data(),l,128);std::memcpy(rightR.data(),r,128);
    stereoGain(dryL.data(),dryR.data(),mix.dryMaster);
    stereoGain(leftL.data(),leftR.data(),mix.activity[0]);stereoGain(rightL.data(),rightR.data(),mix.activity[1]);
    channelWithSend(leftL.data(),leftR.data(),s.sends[0],mix.microphones[0]);
    channelWithSend(rightL.data(),rightR.data(),s.sends[1],mix.microphones[1]);
    ++s.switchBlocks;
    if(float(s.switchBlocks)>150.f){s.roomCabinet=unsigned(s.parameters.stock.cabinet);s.roomSwitchTiming.smoothingMilliseconds=50.f;
        setGainTarget(s.roomCabSwitch,s.roomSwitchTiming,1.f);}
    auto roomL=s.sends[0][s.roomCabinet],roomR=s.sends[1][s.roomCabinet];
    stereoGain(roomL.data(),roomR.data(),s.roomCabSwitch);processRoomLayerBlock32(roomL.data(),roomR.data(),s.room);
    for(unsigned i=0;i<32;++i){l[i]=(rightL[i]+leftL[i])+roomL[i];r[i]=(rightR[i]+leftR[i])+roomR[i];}
    stereoGain(l,r,mix.normalization);stereoGain(l,r,mix.wetMaster);
    for(unsigned i=0;i<32;++i){l[i]=dryL[i]+l[i];r[i]=dryR[i]+r[i];}
}
} // namespace reloaded::dsp::cab
