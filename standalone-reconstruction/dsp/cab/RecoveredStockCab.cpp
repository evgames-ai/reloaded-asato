#include "RecoveredStockCab.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
void stereoGain(float* l,float* r,GainState& state)noexcept{
    std::array<float,32> envelope;renderGainBlock32(envelope.data(),state);
    for(unsigned i=0;i<32;++i){l[i]=envelope[i]*l[i];r[i]=envelope[i]*r[i];}
}
bool valid(const StockCabParameters& p)noexcept{
    if(unsigned(p.cabinet)>=3)return false;
    for(const auto& m:p.mic){
        for(auto index:m.microphone)if(index>=10)return false;
        if(!std::isfinite(m.position)||m.position<0.f||m.position>1.f||
           !std::isfinite(m.distance)||m.distance<0.f||m.distance>1.f||
           !std::isfinite(m.levelDecibels)||m.levelDecibels< -40.f||m.levelDecibels>6.f||
           !std::isfinite(m.pan)||m.pan< -1.f||m.pan>1.f)return false;
    }
    return true;
}
void targetMasters(CabMixState& s)noexcept{
    if(!s.active[0]&&!s.active[1]){
        setGainTarget(s.wetMaster,s.timing,0.f);setGainTarget(s.dryMaster,s.timing,1.f);
    }else{
        setGainTarget(s.normalization,s.timing,s.active[0]&&s.active[1]?s.bothScale:s.singleScale);
        setGainTarget(s.wetMaster,s.timing,1.f);setGainTarget(s.dryMaster,s.timing,0.f);
    }
}
void updateImpulses(StockCabState& s)noexcept{
    // Stock subset of60ed30: switch only when the loader's current gain is0,
    // clear FIR history at the switch, then render/morph before this block.
    const GainTiming loaderTiming{48000.f,25.f};
    for(unsigned side=0;side<2;++side)for(unsigned c=0;c<3;++c)for(unsigned ch=0;ch<2;++ch){
        auto& ir=s.impulses[side][c][ch];auto& mic=s.mix.microphones[side].cabinets[c];
        auto& filter=mic.convolution[ch];auto& gain=mic.loaderGain[ch];
        if(ir.changePending&&gain.current==0.f){
            ir.microphone=ir.requestedMicrophone;ir.dirty=true;ir.changePending=false;
            setGainTarget(gain,loaderTiming,1.f);filter.history.fill(0.f);filter.index=0;
        }
        if(ir.dirty)ir.dirty=renderStockImpulse(Cabinet(c),ir.microphone,ir.morph,filter.reversedImpulse);
    }
}
}
void setCabMicActive(CabMixState& s,unsigned side,bool active)noexcept{
    s.active[side]=active?1u:0u;setGainTarget(s.activity[side],s.timing,active?1.f:0.f);targetMasters(s);
}
void processCabMixBlock32(float* left,float* right,CabMixState& s)noexcept{
    std::array<float,32> dryLeft,dryRight,leftMicLeft,leftMicRight,rightMicLeft,rightMicRight;
    std::memcpy(dryLeft.data(),left,128);std::memcpy(dryRight.data(),right,128);
    std::memcpy(leftMicLeft.data(),left,128);std::memcpy(leftMicRight.data(),right,128);
    std::memcpy(rightMicLeft.data(),left,128);std::memcpy(rightMicRight.data(),right,128);
    stereoGain(dryLeft.data(),dryRight.data(),s.dryMaster);
    stereoGain(leftMicLeft.data(),leftMicRight.data(),s.activity[0]);
    stereoGain(rightMicLeft.data(),rightMicRight.data(),s.activity[1]);
    processCabinetChannelBlock32(leftMicLeft.data(),leftMicRight.data(),s.microphones[0]);
    processCabinetChannelBlock32(rightMicLeft.data(),rightMicRight.data(),s.microphones[1]);
    for(unsigned i=0;i<32;++i){
        left[i]=(rightMicLeft[i]+leftMicLeft[i])+0.f;
        right[i]=(rightMicRight[i]+leftMicRight[i])+0.f;
    }
    stereoGain(left,right,s.normalization);stereoGain(left,right,s.wetMaster);
    for(unsigned i=0;i<32;++i){left[i]=dryLeft[i]+left[i];right[i]=dryRight[i]+right[i];}
}
bool prepareStockCab48k(StockCabState& s,const StockCabParameters& p)noexcept{
    if(!valid(p))return false;
    s.parameters=p;s.prepared=false;
    s.mix.timing={48000.f,10.f};
    s.mix.bothScale=amps::pow10ForAudio(-.6f);s.mix.singleScale=s.mix.bothScale;
    s.mix.normalization={s.mix.bothScale,s.mix.bothScale,0.f};
    s.mix.wetMaster={1.f,1.f,0.f};s.mix.dryMaster={0.f,0.f,0.f};
    for(unsigned side=0;side<2;++side){
        const auto& params=p.mic[side];auto& channel=s.mix.microphones[side];
        channel.selectionTiming={48000.f,50.f};
        channel.currentCabinet=channel.requestedCabinet=unsigned(p.cabinet);channel.transitionPending=0;
        for(unsigned c=0;c<3;++c){
            const float selected=c==unsigned(p.cabinet)?1.f:0.f;channel.cabinetGain[c]={selected,selected,0.f};
            auto& mic=channel.cabinets[c];mic.timing={48000.f,10.f};
            mic.levelAmplitude=1.f;mic.phaseSign=1.f;
            mic.levelPhase={1.f,1.f,0.f};mic.panLeft={1.f,1.f,0.f};mic.panRight={1.f,1.f,0.f};
            mic.rightInput={0.f,0.f,0.f};mic.leftToRight={1.f,1.f,0.f};
            setMicLevel(mic,params.levelDecibels);setMicPhase(mic,params.inverted);
            setMicPanAndStereo(mic,params.pan,params.stereo);
            resetGainToTarget(mic.levelPhase);resetGainToTarget(mic.panLeft);resetGainToTarget(mic.panRight);
            resetGainToTarget(mic.rightInput);resetGainToTarget(mic.leftToRight);
            for(unsigned ch=0;ch<2;++ch){
                mic.loaderGain[ch]={1.f,1.f,0.f};mic.convolution[ch].history.fill(0.f);mic.convolution[ch].index=0;
                auto& ir=s.impulses[side][c][ch];ir.microphone=ir.requestedMicrophone=params.microphone[c];
                ir.changePending=false;ir.dirty=true;
                ir.morph={params.position,params.distance,params.position,params.distance,0.f,0.f,0};
            }
        }
        s.mix.activity[side]={1.f,1.f,0.f};setCabMicActive(s.mix,side,params.active);resetGainToTarget(s.mix.activity[side]);
    }
    targetMasters(s.mix);resetGainToTarget(s.mix.normalization);resetGainToTarget(s.mix.wetMaster);resetGainToTarget(s.mix.dryMaster);
    updateImpulses(s);s.prepared=true;return true;
}
bool setStockCabParameters(StockCabState& s,const StockCabParameters& p)noexcept{
    if(!s.prepared||!valid(p))return false;
    if(p.cabinet!=s.parameters.cabinet)
        for(auto& channel:s.mix.microphones)setCabinetChannelSelection(channel,unsigned(p.cabinet));
    for(unsigned side=0;side<2;++side){
        const auto& old=s.parameters.mic[side];const auto& next=p.mic[side];
        if(old.active!=next.active)setCabMicActive(s.mix,side,next.active);
        for(unsigned c=0;c<3;++c){
            auto& mic=s.mix.microphones[side].cabinets[c];
            if(old.levelDecibels!=next.levelDecibels)setMicLevel(mic,next.levelDecibels);
            if(old.inverted!=next.inverted)setMicPhase(mic,next.inverted);
            if(old.pan!=next.pan||old.stereo!=next.stereo)setMicPanAndStereo(mic,next.pan,next.stereo);
            for(unsigned ch=0;ch<2;++ch){auto& ir=s.impulses[side][c][ch];
                if(old.position!=next.position){setPosition(ir.morph,next.position);ir.dirty=true;}
                if(old.distance!=next.distance){setDistance(ir.morph,next.distance);ir.dirty=true;}
                if(old.microphone[c]!=next.microphone[c]){
                    ir.requestedMicrophone=next.microphone[c];ir.changePending=true;
                    setGainTarget(mic.loaderGain[ch],{48000.f,25.f},0.f);
                }
            }
        }
    }
    s.parameters=p;return true;
}
void processStockCabBlock32(float* left,float* right,StockCabState& s)noexcept{
    if(!s.prepared)return;
    updateImpulses(s);processCabMixBlock32(left,right,s.mix);
}
} // namespace reloaded::dsp::cab
