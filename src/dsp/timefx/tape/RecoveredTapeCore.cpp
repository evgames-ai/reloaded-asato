#include "RecoveredTapeCore.hpp"
#include "RecoveredTapeLifecycle.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>

namespace reloaded::dsp::timefx::tape {
void processTapeCoreBlock32(float* left,float* right,TapeCoreState& s,TapeSaturationArena& arena) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float,32> mono;
    for(unsigned j=0;j<32;++j){const float a=left[j]*.5f,b=right[j]*.5f;mono[j]=a+b;}
    applyTapeSourceGain32(s.feedback.data(),s.feedbackGain);
    for(unsigned j=0;j<32;++j)mono[j]=mono[j]+s.feedback[j];
    processTapeGateBlock32(mono.data(),mono.data(),s.gate);
    processTapeWowFlutterBlock32(mono.data(),s.modulation);
    processTapeSaturationBlock32(mono.data(),s.saturation,arena);
    processTapeTwoBandMonoBlock32(mono.data(),s.filters);
    for(unsigned j=0;j<32;++j){s.ring.samples[s.ring.writeIndex]=mono[j];++s.ring.writeIndex;if(s.ring.writeIndex>=s.ring.size)s.ring.writeIndex-=s.ring.size;}
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    for(unsigned head=0;head<4;++head){
        std::array<float,32> l,r;readTapeHeadBlock32(l.data(),*s.readers[head]);
        if(head==3)s.feedback=l;
        r=l;applyTapeSourceGain32(l.data(),s.heads[head].left);applyTapeSourceGain32(r.data(),s.heads[head].right);
        for(unsigned j=0;j<32;++j){left[j]=l[j]+left[j];right[j]=r[j]+right[j];}
    }
}
void TapeDelayCore::bind() noexcept {
    bindTapeSaturationStorage(dsp.saturation,arena);bindTapeWowFlutterStorage(dsp.modulation);
    dsp.ring.samples=ring.data();for(unsigned j=0;j<4;++j){dsp.readers[j]=&readers[j];readers[j].ring=&dsp.ring;}
}
bool TapeDelayCore::prepare(float fs,float ms,unsigned m,float w,float feedback,float mod,float sh,float dr) {
    if(!(fs>=22050&&fs<=96000&&ms>=16&&ms<=2500&&m<4&&w>=0&&w<=1&&feedback>=0&&feedback<=95
         &&mod>=0&&mod<=3&&sh>=0&&sh<=1&&dr>=0&&dr<=1))return false;
    rate=fs;time=ms;mode=m;width=w;feedbackPercent=feedback;modulation=mod;shape=sh;drive=dr;
    const auto count=32-static_cast<std::int32_t>((rate*-2500.0f)*.001f);
    ring.assign(static_cast<std::size_t>(count),0.0f);dsp={};dsp.ring={ring.data(),count,rate,0,0};
    for(unsigned j=0;j<4;++j){dsp.heads[j].left={48000,10,0,0,0};dsp.heads[j].right={48000,10,0,0,0};prepareTapeFractionalReader(readers[j],dsp.ring,rate,16);}
    resetTapeSaturation(dsp.saturation,arena,rate,drive*10.0f);
    resetRecoveredTapeWowFlutter(dsp.modulation,rate,modulation,shape);
    resetTapeGate(dsp.gate,-103.0f);
    // The outer 61b790 constructor configures this feedback conditioning pair;
    // processing applies the high pass (band1) before the low pass (band0).
    prepareTapeMonoBand(dsp.filters.bands[0],rate,RecoveredFilterType::lowpassSecond,6000.0f,0x1.69fbe8p-1f,1.0f);
    prepareTapeMonoBand(dsp.filters.bands[1],rate,RecoveredFilterType::highpassSecond,150.0f,0x1.69fbe8p-1f,1.0f);
    dsp.feedbackGain={48000,10,0,0,0};setFeedbackPercent(feedback,true);bind();refresh(true);prepared=true;return true;
}
void TapeDelayCore::refresh(bool snap) noexcept {
    const auto& selected=recoveredTapeMode(mode);
    for(unsigned j=0;j<4;++j){const auto& p=selected[j];
        const float pan=p.pan-((1.0f-width)*p.pan)*p.widthPan;setTapeHeadPanAndLevel(dsp.heads[j],pan,p.level);
        const float factor=(1.0f-width)*p.timeWidthOffset+(1.0f-p.timeWidthOffset);
        const float desired=std::fmax(std::fmin((factor*time)*p.timeRatio,2500.0f)-5.0f,16.0f);
        readers[j].targetMilliseconds=desired;
        if(snap){readers[j].currentMilliseconds=readers[j].lastMilliseconds=desired;snapTapeSourceGain(dsp.heads[j].left);snapTapeSourceGain(dsp.heads[j].right);}
    }
}
void TapeDelayCore::reset() noexcept {if(prepared)resetTapeCoreSource(dsp,arena);}
void TapeDelayCore::processBlock32(float* left,float* right) noexcept {if(prepared)processTapeCoreBlock32(left,right,dsp,arena);}
bool TapeDelayCore::setTimeMilliseconds(float x,bool snap) noexcept {if(!(x>=16&&x<=2500))return false;time=x;refresh(snap);return true;}
bool TapeDelayCore::setMode(unsigned x,bool snap) noexcept {if(x>=4)return false;mode=x;refresh(snap);return true;}
bool TapeDelayCore::setWidth(float x,bool snap) noexcept {if(!(x>=0&&x<=1))return false;width=x;refresh(snap);return true;}
bool TapeDelayCore::setSyncTime(unsigned note,float tempo,bool snap) noexcept {if(note>20||!(tempo>0&&std::isfinite(tempo)))return false;time=(60000.0f/tempo)*recoveredTapeSyncRatio(note);refresh(snap);return true;}
bool TapeDelayCore::setFeedbackPercent(float x,bool snap) noexcept {if(!(x>=0&&x<=95))return false;feedbackPercent=x;setTapeSourceGainTarget(dsp.feedbackGain,x*.01f);if(snap)snapTapeSourceGain(dsp.feedbackGain);return true;}
bool TapeDelayCore::setDrive(float x) noexcept {if(!setTapeSaturationDrive(dsp.saturation,x))return false;drive=x;return true;}
bool TapeDelayCore::setModulation(float level,float sh) noexcept {if(!(level>=0&&level<=3&&sh>=0&&sh<=1))return false;modulation=level;shape=sh;setTapeModulationLevel(dsp.modulation,level);return setTapeModulationShape(dsp.modulation.model,sh);}
}
