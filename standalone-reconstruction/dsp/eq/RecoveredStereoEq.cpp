#include "RecoveredStereoEq.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::eq {
namespace {
bool complete(const GainState& g) noexcept {return std::fabs(g.target-g.current)<=1.e-5f||g.remainingSamples<=0.f;}
void stereoGain(float* l,float* r,GainState& state) noexcept {
    std::array<float,32> gains;renderGainBlock32(gains.data(),state);
    for(unsigned i=0;i<32;++i){l[i]=gains[i]*l[i];r[i]=gains[i]*r[i];}
}
void stereoRing(float* l,float* r,StereoRing128& s) noexcept {
    for(unsigned i=0;i<32;++i) {
        const auto index=s.index,read=(index-s.delay)&127u;
        std::memcpy(&s.history[0][index],l+i,4);std::memcpy(&s.history[1][index],r+i,4);
        std::memcpy(l+i,&s.history[0][read],4);std::memcpy(r+i,&s.history[1][read],4);
        s.index=(index+1)&127u;
    }
}
void finishBypass(BypassFade& s) noexcept {
    if(s.current!=0&&s.requested==0&&!complete(s.dry))return;
    if(s.current!=0&&s.requested==0) {
        s.current=0;s.transitioning=0;setGainTarget(s.wet,s.wetTiming,1.f);
    }
    if(s.current==0&&s.requested!=0&&complete(s.wet)) {
        s.current=s.requested;s.transitioning=0;setGainTarget(s.dry,s.dryTiming,1.f);
    }
}
void requestBypass(bool bypass,BypassFade& s) noexcept {
    if(s.transitioning) {
        if(s.current!=0&&s.requested==0){s.current=0;setGainTarget(s.wet,s.wetTiming,1.f);}
        if(s.current==0&&s.requested!=0){s.current=s.requested;setGainTarget(s.dry,s.dryTiming,1.f);}
        s.transitioning=0;
    }
    if(s.requested!=unsigned(bypass)) {
        s.requested=unsigned(bypass);
        if(s.current!=0&&!bypass)setGainTarget(s.dry,s.dryTiming,0.f);
        if(s.current==0&&bypass)setGainTarget(s.wet,s.wetTiming,0.f);
        s.transitioning=1;
    }
}
void prepareBypass(bool bypass,BypassFade& s) noexcept {
    s=BypassFade{};s.current=s.requested=unsigned(bypass);
    s.wet={bypass?0.f:1.f,bypass?0.f:1.f,0.f};s.dry={bypass?1.f:0.f,bypass?1.f:0.f,0.f};
}
void updateBank(const EqBankParameters& p,EqBankState& s,bool snap) noexcept {
    constexpr float frequencies[]{65,125,250,500,1000,2000,4000,8000,16000};
    for(unsigned i=0;i<11;++i) {
        auto& b=s.dynamic.bands[i];
        b.frequency=i<9?frequencies[i]:i==9?p.highpass:p.lowpass;
        b.q=0x1.6a0902p-1f;
        if(i<9)b.linearGain=amps::pow10ForAudio(p.bandDecibels[i]*.05f);
        else if(snap)b.linearGain=1.f; // HP/LP callbacks change frequency only.
        b.type=i==0?RecoveredFilterType::lowShelfSecond:i==8?RecoveredFilterType::highShelfSecond:
            i==9?RecoveredFilterType::highpassSecond:i==10?RecoveredFilterType::lowpassSecond:RecoveredFilterType::peak;
        const bool bypass=i==9?p.highpass<=20.f:i==10?p.lowpass>=20000.f:false;
        for(unsigned channel=0;channel<2;++channel) {
            auto& stage=s.dynamic.cascade.channels[channel][i];
            if(snap) {
                stage=EqBiquadStageState{};
                stage.wet={bypass?0.f:1.f,bypass?0.f:1.f,0.f};
                stage.dry={bypass?1.f:0.f,bypass?1.f:0.f,0.f};
            } else {
                const GainTiming time{48000.f,10.f};
                setGainTarget(stage.wet,time,bypass?0.f:1.f);setGainTarget(stage.dry,time,bypass?1.f:0.f);
            }
        }
        if(snap) {
            b.currentFrequency=b.frequency;b.currentQ=b.q;b.currentGain=b.linearGain;b.changedFlags=0;
            // Preparation uses the standalone designer57a820, whose tangent
            // argument divides by48000; processing replaces it every4frames.
            s.dynamic.cascade.coefficients[i]=makeRecoveredFilterCoefficients(b.type,b.frequency,b.q,b.linearGain,48000.f);
        }
    }
    if(snap)prepareBypass(p.bypassed,s.bypass);
    else if(s.bypass.requested!=unsigned(p.bypassed))requestBypass(p.bypassed,s.bypass);
}
}
void processEqBankBlock32(float* l,float* r,EqBankState& s) noexcept {
    std::array<float,32> dryL,dryR;std::memcpy(dryL.data(),l,128);std::memcpy(dryR.data(),r,128);
    processDynamicEqBlock32(l,r,s.dynamic);stereoRing(dryL.data(),dryR.data(),s.dryAlignment);
    stereoGain(dryL.data(),dryR.data(),s.bypass.dry);stereoGain(l,r,s.bypass.wet);
    for(unsigned i=0;i<32;++i){l[i]=l[i]+dryL[i];r[i]=r[i]+dryR[i];}
    finishBypass(s.bypass);
}
void processEqComboBlock32(float* l,float* r,EqComboState& s) noexcept {
    std::array<std::array<std::array<float,32>,2>,3> bank;
    for(unsigned i=0;i<3;++i) {
        std::memcpy(bank[i][0].data(),l,128);std::memcpy(bank[i][1].data(),r,128);
        stereoRing(bank[i][0].data(),bank[i][1].data(),s.alignment[i]);
    }
    if(s.current>=0&&s.current<3)processEqBankBlock32(bank[s.current][0].data(),bank[s.current][1].data(),s.banks[s.current]);
    for(unsigned i=0;i<3;++i)stereoGain(bank[i][0].data(),bank[i][1].data(),s.fade[i]);
    for(unsigned i=0;i<32;++i) {
        l[i]=((0.f+bank[0][0][i])+bank[1][0][i])+bank[2][0][i];
        r[i]=((0.f+bank[0][1][i])+bank[1][1][i])+bank[2][1][i];
    }
    if(s.current!=s.requested&&complete(s.fade[s.current])) {
        s.current=s.requested;s.transitioning=0;setGainTarget(s.fade[s.current],s.timing[s.current],1.f);
    }
}
void processStereoEqBlock32(float* l,float* r,StereoEqState& s) noexcept {
    std::array<float,32> dryL,dryR;std::memcpy(dryL.data(),l,128);std::memcpy(dryR.data(),r,128);
    processEqComboBlock32(l,r,s.combo);stereoRing(dryL.data(),dryR.data(),s.dryAlignment);
    stereoGain(dryL.data(),dryR.data(),s.bypass.dry);stereoGain(l,r,s.bypass.wet);
    for(unsigned i=0;i<32;++i){l[i]=l[i]+dryL[i];r[i]=r[i]+dryR[i];}
    finishBypass(s.bypass);
}
void prepareStereoEq48k(const StereoEqParameters& p,StereoEqState& s) noexcept {
    s=StereoEqState{};
    for(unsigned i=0;i<3;++i) {
        updateBank(p.banks[i],s.combo.banks[i],true);
        const float active=p.selected==static_cast<int>(i)?1.f:0.f;s.combo.fade[i]={active,active,0.f};
    }
    s.combo.current=s.combo.requested=p.selected;prepareBypass(p.bypassed,s.bypass);
}
void setStereoEqParameters(const StereoEqParameters& p,StereoEqState& s) noexcept {
    for(unsigned i=0;i<3;++i)updateBank(p.banks[i],s.combo.banks[i],false);
    if(p.selected!=s.combo.requested) {
        if(s.combo.transitioning) {
            s.combo.current=s.combo.requested;s.combo.transitioning=0;
            setGainTarget(s.combo.fade[s.combo.current],s.combo.timing[s.combo.current],1.f);
        }
        s.combo.requested=p.selected;
        for(unsigned i=0;i<3;++i)if(static_cast<int>(i)!=p.selected)setGainTarget(s.combo.fade[i],s.combo.timing[i],0.f);
        s.combo.transitioning=1;
    }
    if(s.bypass.requested!=unsigned(p.bypassed))requestBypass(p.bypassed,s.bypass);
}
}
