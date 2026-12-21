#include "RecoveredMacStereoEq.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <math.h>

namespace reloaded::dsp::eq::mac {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
namespace {
bool complete(const GainState& g) noexcept {return std::fabs(g.target-g.current)<=1.e-5f||g.remainingSamples<=0.f;}
bool target(GainState& g,GainTiming time,float value) noexcept {
    if(std::fabs(g.target-value)<=1.e-5f)return false;
    g.target=value;
    const float whole=std::floor((time.sampleRate*.001f)*time.smoothingMilliseconds);
    const float remainder=::fmodf(whole,32.f);
    const float selected=remainder<16.f?whole:whole+32.f;
    g.remainingSamples=std::round(selected-remainder);return true;
}
void snap(GainState& g) noexcept {g.current=g.target;g.remainingSamples=0.f;}
void desiredSnap(GainState& g,float value) noexcept {if(std::fabs(g.target-value)>1.e-5f)g.target=value;snap(g);}
void ring(float* l,float* r,StereoRing128& s) noexcept {
    for(unsigned i=0;i<32;++i) {
        const auto at=s.index,read=(at-s.delay)&127u;
        std::memcpy(&s.history[0][at],l+i,4);std::memcpy(&s.history[1][at],r+i,4);
        std::memcpy(l+i,&s.history[0][read],4);std::memcpy(r+i,&s.history[1][read],4);
        s.index=(at+1)&127u;
    }
}
void scheduleBypass(bool value,BypassFade& s) noexcept {
    if(s.transitioning) {
        if(s.current!=0&&s.requested==0){s.current=0;target(s.wet,s.wetTiming,1.f);}
        if(s.current==0&&s.requested!=0){s.current=s.requested;target(s.dry,s.dryTiming,1.f);}
        s.transitioning=0;
    }
    if(s.requested!=unsigned(value)) {
        s.requested=unsigned(value);
        if(s.current!=0&&!value)target(s.dry,s.dryTiming,0.f);
        if(s.current==0&&value)target(s.wet,s.wetTiming,0.f);
        s.transitioning=1;
    }
}
void finishBypass(BypassFade& s) noexcept {
    if(s.current!=0&&s.requested==0) {
        if(!complete(s.dry))return;
        s.current=0;s.transitioning=0;target(s.wet,s.wetTiming,1.f);
    }
    if(s.current==0&&s.requested!=0&&complete(s.wet)) {
        s.current=s.requested;s.transitioning=0;target(s.dry,s.dryTiming,1.f);
    }
}
void prepareBypass48k(BypassFade& s) noexcept {
    s.current=s.requested;s.wetTiming.sampleRate=s.dryTiming.sampleRate=48000.f;
    desiredSnap(s.wet,s.current?0.f:1.f);desiredSnap(s.dry,s.current?1.f:0.f);
    // Source prepare does not clear the pending/transition byte.
}
void resetCascade(EqCascade11State& s,const StageBypassFlags& flags) noexcept {
    for(unsigned c=0;c<2;++c)for(unsigned i=0;i<11;++i) {
        auto& z=s.channels[c][i];z.z1=z.z2=0.f;
        desiredSnap(z.wet,flags[i]?0.f:1.f);desiredSnap(z.dry,flags[i]?1.f:0.f);
    }
}
void stageBypass(bool value,unsigned i,EqBankState& s,StageBypassFlags& flags) noexcept {
    flags[i]=unsigned(value);
    for(auto& channel:s.dynamic.cascade.channels) {
        target(channel[i].wet,{48000.f,10.f},value?0.f:1.f);
        target(channel[i].dry,{48000.f,10.f},value?1.f:0.f);
    }
}
void privateControls(const EqBankParameters& p,EqBankState& s,StageBypassFlags& flags,bool force) noexcept {
    //17289dc+i*0x34: FMUL native dB by3d4ccccd then ordinary __exp10f.
    for(unsigned i=0;i<9;++i)s.dynamic.bands[i].linearGain=::__exp10f(p.bandDecibels[i]*.05f);
    if(force||s.dynamic.bands[9].frequency!=p.highpass) {
        s.dynamic.bands[9].frequency=p.highpass;stageBypass(p.highpass<=20.f,9,s,flags);
    }
    if(force||s.dynamic.bands[10].frequency!=p.lowpass) {
        s.dynamic.bands[10].frequency=p.lowpass;stageBypass(p.lowpass>=20000.f,10,s,flags);
    }
}
void scheduleSelection(std::int32_t selected,EqComboState& s) noexcept {
    selected=std::clamp(selected,0,2);
    if(s.transitioning) {
        if(s.current!=s.requested){s.current=s.requested;if(s.current>=0&&s.current<3)target(s.fade[s.current],s.timing[s.current],1.f);}
        s.transitioning=0;
    }
    if(s.requested==selected)return;
    s.requested=selected;
    for(unsigned i=0;i<3;++i)if(int(i)!=selected)target(s.fade[i],s.timing[i],0.f);
    s.transitioning=1;
}
void processCombo(float* l,float* r,EqComboState& s) noexcept {
    std::array<std::array<std::array<float,32>,2>,3> bank;
    for(unsigned i=0;i<3;++i) {
        std::memcpy(bank[i][0].data(),l,128);std::memcpy(bank[i][1].data(),r,128);
        ring(bank[i][0].data(),bank[i][1].data(),s.alignment[i]);
    }
    if(s.current>=0&&s.current<3)mac::processEqBankBlock32(bank[s.current][0].data(),bank[s.current][1].data(),s.banks[s.current]);
    for(unsigned i=0;i<3;++i)processStereoGainBlock32(bank[i][0].data(),bank[i][1].data(),s.fade[i]);
    for(unsigned i=0;i<32;++i) {
        l[i]=((0.f+bank[0][0][i])+bank[1][0][i])+bank[2][0][i];
        r[i]=((0.f+bank[0][1][i])+bank[1][1][i])+bank[2][1][i];
    }
    if(s.current!=s.requested&&s.current>=0&&s.current<3&&complete(s.fade[s.current])) {
        s.current=s.requested;s.transitioning=0;target(s.fade[s.current],s.timing[s.current],1.f);
    }
}
}

void constructEqBankCold(EqBankState& s,StageBypassFlags& flags) noexcept {
    s=EqBankState{};flags.fill(0);
    constexpr float frequencies[]{65,125,250,500,1000,2000,4000,8000,16000,20,20000};
    constexpr unsigned types[]{6,4,4,4,4,4,4,4,8,3,1};
    for(unsigned i=0;i<11;++i) {
        auto& b=s.dynamic.bands[i];b.frequency=b.currentFrequency=frequencies[i];
        b.q=b.currentQ=0x1.6a0902p-1f;b.linearGain=b.currentGain=0.f;
        b.type=static_cast<RecoveredFilterType>(types[i]);b.changedFlags=0;b.smoothing=.005f;
        s.dynamic.cascade.coefficients[i]=EqBiquadCoefficients{};
        for(auto& channel:s.dynamic.cascade.channels)channel[i]={0.f,0.f,{0.f,0.f,0.f},{0.f,0.f,0.f}};
    }
    s.bypass=BypassFade{};s.bypass.wet={0.f,0.f,0.f};s.bypass.dry={0.f,0.f,0.f};
}
void prepareEqBankSource48k(EqBankState& s,const StageBypassFlags& flags) noexcept {
    prepareNumericInner(s.dynamic,flags);prepareBypass48k(s.bypass);
    for(auto& channel:s.dryAlignment.history)channel.fill(0.f);
}
void resetEqBankSource(EqBankState& s,const StageBypassFlags& flags) noexcept {
    resetCascade(s.dynamic.cascade,flags);snap(s.bypass.wet);snap(s.bypass.dry);
    for(auto& channel:s.dryAlignment.history)channel.fill(0.f);
}
void setEqBankParameters(const EqBankParameters& p,EqBankState& s,StageBypassFlags& flags,bool force) noexcept {
    if(force||s.bypass.requested!=unsigned(p.bypassed))scheduleBypass(p.bypassed,s.bypass);
    privateControls(p,s,flags,force);
}
void processEqBankBlock32(float* l,float* r,EqBankState& s) noexcept {
    std::array<float,32> dl,dr;std::memcpy(dl.data(),l,128);std::memcpy(dr.data(),r,128);
    processDynamicBlock32(l,r,s.dynamic);ring(dl.data(),dr.data(),s.dryAlignment);
    processStereoGainBlock32(dl.data(),dr.data(),s.bypass.dry);processStereoGainBlock32(l,r,s.bypass.wet);
    for(unsigned i=0;i<32;++i){l[i]=l[i]+dl[i];r[i]=r[i]+dr[i];}
    finishBypass(s.bypass);
}
StereoEqSourceState::StereoEqSourceState() noexcept {constructStereoEqCold(*this);}
void constructStereoEqCold(StereoEqSourceState& s) noexcept {
    s.audio=::reloaded::dsp::eq::StereoEqState{};
    for(unsigned i=0;i<3;++i)constructEqBankCold(s.audio.combo.banks[i],s.stageBypass[i]);
    s.audio.combo.current=s.audio.combo.requested=0;s.audio.combo.transitioning=0;
    for(auto& fade:s.audio.combo.fade)fade={0.f,0.f,0.f};
    s.audio.bypass.wet={0.f,0.f,0.f};s.audio.bypass.dry={0.f,0.f,0.f};
}
void prepareStereoEq48k(const StereoEqParameters& p,StereoEqSourceState& s) noexcept {
    for(unsigned i=0;i<3;++i)prepareEqBankSource48k(s.audio.combo.banks[i],s.stageBypass[i]);
    //172524c loads requested@35ec and writes active@35f0, preserving pending.
    s.audio.combo.current=s.audio.combo.requested;
    for(unsigned i=0;i<3;++i){s.audio.combo.timing[i].sampleRate=48000.f;desiredSnap(s.audio.combo.fade[i],int(i)==s.audio.combo.current?1.f:0.f);for(auto& channel:s.audio.combo.alignment[i].history)channel.fill(0.f);}
    prepareBypass48k(s.audio.bypass);for(auto& channel:s.audio.dryAlignment.history)channel.fill(0.f);
    for(unsigned i=0;i<3;++i)scheduleBypass(p.banks[i].bypassed,s.audio.combo.banks[i].bypass);
    scheduleSelection(p.selected,s.audio.combo);scheduleBypass(p.bypassed,s.audio.bypass);
    for(unsigned i=0;i<3;++i)privateControls(p.banks[i],s.audio.combo.banks[i],s.stageBypass[i],true);
}
void setStereoEqParameters(const StereoEqParameters& p,StereoEqSourceState& s) noexcept {
    for(unsigned i=0;i<3;++i)if(s.audio.combo.banks[i].bypass.requested!=unsigned(p.banks[i].bypassed))scheduleBypass(p.banks[i].bypassed,s.audio.combo.banks[i].bypass);
    if(std::clamp(p.selected,0,2)!=s.audio.combo.requested)scheduleSelection(p.selected,s.audio.combo);
    if(s.audio.bypass.requested!=unsigned(p.bypassed))scheduleBypass(p.bypassed,s.audio.bypass);
    for(unsigned i=0;i<3;++i)privateControls(p.banks[i],s.audio.combo.banks[i],s.stageBypass[i],false);
}
void processStereoEqBlock32(float* l,float* r,StereoEqSourceState& s) noexcept {
    std::array<float,32> dl,dr;std::memcpy(dl.data(),l,128);std::memcpy(dr.data(),r,128);
    processCombo(l,r,s.audio.combo);ring(dl.data(),dr.data(),s.audio.dryAlignment);
    processStereoGainBlock32(dl.data(),dr.data(),s.audio.bypass.dry);processStereoGainBlock32(l,r,s.audio.bypass.wet);
    for(unsigned i=0;i<32;++i){l[i]=l[i]+dl[i];r[i]=r[i]+dr[i];}finishBypass(s.audio.bypass);
}
void resetStereoEqSource(StereoEqSourceState& s) noexcept {
    for(unsigned i=0;i<3;++i)resetEqBankSource(s.audio.combo.banks[i],s.stageBypass[i]);
    for(unsigned i=0;i<3;++i){snap(s.audio.combo.fade[i]);for(auto& channel:s.audio.combo.alignment[i].history)channel.fill(0.f);}
    snap(s.audio.bypass.wet);snap(s.audio.bypass.dry);for(auto& channel:s.audio.dryAlignment.history)channel.fill(0.f);
}
namespace detail {
void requestBypass(bool value,BypassFade& s) noexcept {scheduleBypass(value,s);}
void requestSelection(std::int32_t value,EqComboState& s) noexcept {scheduleSelection(value,s);}
}
}
