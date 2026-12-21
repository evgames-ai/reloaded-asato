#include "RecoveredTapeHeads.hpp"
#include <algorithm>
#include <cmath>

namespace reloaded::dsp::timefx::tape {
namespace {
// Literal constructor stores in 0x14061b790, full-object +0x3b8..+0x4f7.
// Five floats per head; descriptor pointers select four entries per mode.
constexpr std::array<std::array<TapeModeHead,4>,4> modes{{
 {{{.5f,0,0,0,0},{.66f,0,0,0,0},{1,-100,1,0,.03f},{1,100,1,0,0}}},
 {{{.5f,-100,1,1,0},{.66f,0,0,0,0},{1,0,0,0,0},{1,100,1,1,0}}},
 {{{.5f,0,0,0,0},{.66f,-100,1,1,0},{1,0,0,0,0},{1,100,1,1,0}}},
 {{{.5f,0,1,1,0},{.66f,-100,1,1,0},{1,0,0,0,0},{1,100,1,1,0}}}
}};
// Original read-only array 0x145a48fe0, indexed by delaySyncNote (0..20).
constexpr std::array<float,21> notes{{
 .0416666679084301f,.0625f,.0833333358168602f,.09375f,.125f,.1666666716337204f,
 .1875f,.25f,.3333333432674408f,.375f,.5f,.6666666865348816f,.75f,1,
 1.3333333730697632f,1.5f,2,2.6666667461395264f,3,4,6
}};
}
const std::array<TapeModeHead,4>& recoveredTapeMode(unsigned mode) noexcept{return modes[std::min(mode,3u)];}
float recoveredTapeSyncRatio(unsigned note) noexcept{return notes[std::min(note,20u)];}

bool TapeHeadBank::prepare(float sampleRate,float milliseconds,unsigned selected,
                           float stereoWidth,float feedbackPercent){
    if(!(sampleRate>=8000 && sampleRate<=96000 && milliseconds>=16 && milliseconds<=2500
         && selected<4 && stereoWidth>=0 && stereoWidth<=1 && feedbackPercent>=0 && feedbackPercent<=95))return false;
    rate=sampleRate;time=milliseconds;mode=selected;width=stereoWidth;
    // 0x14061e190 computes 32 - trunc((Fs * -2500) * .001), then allocates.
    const auto count=32-static_cast<std::int32_t>((rate*-2500.0f)*.001f);
    storage.assign(static_cast<std::size_t>(count),0.0f);
    ring={storage.data(),count,rate,0,0};
    for(unsigned i=0;i<4;++i){
        heads[i]={};heads[i].left.sampleRate=heads[i].right.sampleRate=48000;
        heads[i].left.milliseconds=heads[i].right.milliseconds=10.0f;
        prepareTapeFractionalReader(readers[i],ring,rate,16.0f);
    }
    feedback.fill(0.0f);feedbackGain={48000,10,0,0,0};
    setFeedbackPercent(feedbackPercent,true);refresh(true);
    return true;
}
void TapeHeadBank::refresh(bool snap) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for(unsigned i=0;i<4;++i){
        const auto& p=modes[mode][i];
        const float pan=p.pan-((1.0f-width)*p.pan)*p.widthPan;
        setTapeHeadPanAndLevel(heads[i],pan,p.level);
        const float timingScale=(1.0f-width)*p.timeWidthOffset+(1.0f-p.timeWidthOffset);
        const float desired=std::fmax(std::fmin((timingScale*time)*p.timeRatio,2500.0f)-5.0f,16.0f);
        readers[i].targetMilliseconds=desired;
        if(snap){readers[i].currentMilliseconds=readers[i].lastMilliseconds=desired;
                 snapTapeSourceGain(heads[i].left);snapTapeSourceGain(heads[i].right);}
    }
}
void TapeHeadBank::reset() noexcept {
    std::fill(storage.begin(),storage.end(),0.0f);ring.writeIndex=0;
    feedback.fill(0.0f);snapTapeSourceGain(feedbackGain);refresh(true);
}
bool TapeHeadBank::setTimeMilliseconds(float ms,bool snap) noexcept {
    if(!(ms>=16 && ms<=2500))return false;time=ms;refresh(snap);return true;
}
bool TapeHeadBank::setMode(unsigned selected,bool snap) noexcept {
    if(selected>=4)return false;mode=selected;refresh(snap);return true;
}
bool TapeHeadBank::setWidth(float value,bool snap) noexcept {
    if(!(value>=0 && value<=1))return false;width=value;refresh(snap);return true;
}
bool TapeHeadBank::setFeedbackPercent(float percent,bool snap) noexcept {
    if(!(percent>=0 && percent<=95))return false;
    setTapeSourceGainTarget(feedbackGain,percent*.01f);
    if(snap)snapTapeSourceGain(feedbackGain);return true;
}
bool TapeHeadBank::setSyncTime(unsigned note,float tempo,bool snap) noexcept {
    if(note>20 || !(tempo>0 && std::isfinite(tempo)))return false;
    time=(60000.0f/tempo)*notes[note];refresh(snap);return true;
}
void TapeHeadBank::addFeedbackToInputBlock32(float* mono) noexcept {
    applyTapeSourceGain32(feedback.data(),feedbackGain);
    for(unsigned i=0;i<32;++i)mono[i]=mono[i]+feedback[i];
}
void TapeHeadBank::processConditionedBlock32(const float* mono,float* left,float* right) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for(unsigned i=0;i<32;++i){ring.samples[ring.writeIndex]=mono[i];++ring.writeIndex;if(ring.writeIndex>=ring.size)ring.writeIndex-=ring.size;}
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    for(unsigned head=0;head<4;++head){
        std::array<float,32> l,r;
        readTapeHeadBlock32(l.data(),readers[head]);
        if(head==3)feedback=l;
        r=l;
        applyTapeSourceGain32(l.data(),heads[head].left);
        applyTapeSourceGain32(r.data(),heads[head].right);
        for(unsigned i=0;i<32;++i){left[i]=l[i]+left[i];right[i]=r[i]+right[i];}
    }
}
} // namespace reloaded::dsp::timefx::tape
