#include "RecoveredLeadMono.hpp"
#include "RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
float f32(std::uint32_t bits) noexcept {float x;std::memcpy(&x,&bits,4);return x;}
#include "LeadCompensationData.inc"
float curveValue(const std::array<std::uint32_t,22>& curve,float input) noexcept {
    for(unsigned point=1;point<11;++point) {
        const float right=f32(curve[point*2]);
        if(input<=right) {
            const float left=f32(curve[(point-1)*2]),low=f32(curve[(point-1)*2+1]);
            return ((f32(curve[point*2+1])-low)/(right-left))*(input-left)+low;
        }
    }
    return f32(curve[21]);
}
void multiply(float* samples,float gain) noexcept {for(unsigned i=0;i<32;++i)samples[i]=gain*samples[i];}
std::array<bool,3> booleans(const LeadMonoState& s) noexcept {
    return {{bool(s.categories[0]),bool(s.categories[1]),bool(s.categories[2])}};
}
}
float leadRemapGain(float normalized) noexcept {
    if(normalized<=.2f)return ((.2f-.15f)/(.2f-0.f))*(normalized-0.f)+.15f;
    if(normalized<=1.f)return ((1.f-.2f)/(1.f-.2f))*(normalized-.2f)+.2f;
    return 1.f;
}
float leadCompensationDecibels(unsigned curve,float normalized) noexcept {
    switch(curve) {
        case 0:return curveValue(normalFrontCurve,normalized);
        case 1:return curveValue(normalBackPreCurve,normalized);
        case 2:return curveValue(normalBackPostCurve,normalized);
        case 3:return curveValue(alternateFrontCurve,normalized);
        case 4:return curveValue(alternateBackPreCurve,normalized);
        default:return curveValue(alternateBackPostCurve,normalized);
    }
}
void setLeadMonoControls(const LeadControls& c,LeadMonoState& s) noexcept {
    s.controls=c;
    s.frontControls={{c.volume,c.treble,c.middle,c.bass,leadRemapGain(c.gain)}};
    s.backControls={{c.presence,c.master,c.volume,c.internalContinuous}};
    s.categories={{unsigned(std::round(c.shift)>0.f),unsigned(std::round(c.bright)>0.f),
        unsigned(std::round(c.internalBoolean)>0.f)}};
    s.frontGain[0]=pow10ForAudio(leadCompensationDecibels(0,c.volume)*.05f);
    s.backPreGain[0]=pow10ForAudio(leadCompensationDecibels(1,c.volume)*.05f);
    s.backPostGain[0]=pow10ForAudio(leadCompensationDecibels(2,c.master)*.05f);
    s.frontGain[1]=pow10ForAudio(leadCompensationDecibels(3,c.volume)*.05f);
    s.backPreGain[1]=pow10ForAudio(leadCompensationDecibels(5,c.volume)*.05f);
    s.backPostGain[1]=pow10ForAudio(leadCompensationDecibels(4,c.master)*.05f);
    setGainTarget(s.shiftGain,s.outputTiming,pow10ForAudio((std::round(c.shift)>0.f?-2.f:-5.f)*.05f));
}
void setLeadMonoOutputDecibels(float decibels,LeadMonoState& s) noexcept {
    const float gain=pow10ForAudio(decibels*.05f);
    for(auto& smoother:s.outputGain)setGainTarget(smoother,s.outputTiming,gain);
}
void prepareLeadMono(float sampleRate,const LeadControls& controls,float outputDecibels,
    unsigned path,LeadMonoState& s) noexcept {
    s=LeadMonoState{};
    s.outputTiming.sampleRate=s.polarityTiming.sampleRate=s.fadeTiming.sampleRate=sampleRate;
    setLeadMonoControls(controls,s);
    prepareLeadFront(s.frontControls,booleans(s),s.front);
    prepareLeadBack(s.backControls,s.back);
    prepareLeadAlternateFront(s.frontControls,booleans(s),s.alternateFront);
    prepareLeadAlternateBack(s.backControls,s.alternateBack);
    setLeadMonoOutputDecibels(outputDecibels,s);
    for(unsigned i=0;i<2;++i) {
        resetGainToTarget(s.outputGain[i]);
        setGainTarget(s.polarityGain[i],s.polarityTiming,1.f);resetGainToTarget(s.polarityGain[i]);
        s.pathFade[i]={0.f,0.f,0.f};
        setGainTarget(s.pathFade[i],s.fadeTiming,i==unsigned(path>0)?1.f:0.f);resetGainToTarget(s.pathFade[i]);
    }
    resetGainToTarget(s.shiftGain);
    setGainTarget(s.shiftPolarity,s.polarityTiming,1.f);resetGainToTarget(s.shiftPolarity);
    s.currentPath=s.requestedPath=unsigned(path>0);
}
void requestLeadMonoPath(unsigned path,LeadMonoState& s) noexcept {
    if(s.pathTransition) {
        if(s.currentPath==0&&s.requestedPath==1){s.currentPath=1;setGainTarget(s.pathFade[1],s.fadeTiming,1.f);}
        if(s.currentPath==1&&s.requestedPath==0){s.currentPath=0;setGainTarget(s.pathFade[0],s.fadeTiming,1.f);}
        s.pathTransition=0;
    }
    const unsigned next=unsigned(path>0);
    if(s.requestedPath!=next) {
        s.requestedPath=next;
        if(next==0&&s.currentPath==1)setGainTarget(s.pathFade[1],s.fadeTiming,0.f);
        if(next==1&&s.currentPath==0)setGainTarget(s.pathFade[0],s.fadeTiming,0.f);
        s.pathTransition=1;
    }
}
void processLeadMonoBlock32(float* samples,LeadMonoState& s) noexcept {
    std::array<std::array<float,32>,2> paths;
    for(auto& path:paths)std::memcpy(path.data(),samples,128);
    processRingDelayBlock32(paths[s.alignmentPath].data(),s.alignment);
    if(s.currentPath==0) {
        float* path=paths[0].data();multiply(path,pow10ForAudio(f32(0xbeb33333)));
        updateLeadFrontCondition(s.frontControls,booleans(s),s.front);
        processLeadFrontBlock32(path,path,s.front);multiply(path,s.frontGain[0]);multiply(path,s.backPreGain[0]);
        updateLeadBackCondition(s.backControls,s.back);processLeadBackBlock32(path,path,s.back);
        multiply(path,s.backPostGain[0]);multiply(path,pow10ForAudio(f32(0x3f666667)));
        processGainBlock32(path,s.outputGain[0]);processGainBlock32(path,s.polarityGain[0]);
    }
    if(s.currentPath==1) {
        float* path=paths[1].data();multiply(path,pow10ForAudio(-.4f));
        updateLeadAlternateFrontCondition(s.frontControls,booleans(s),s.alternateFront);
        processLeadAlternateFrontBlock32(path,s.alternateFront);multiply(path,s.frontGain[1]);multiply(path,s.backPreGain[1]);
        updateLeadAlternateBackCondition(s.backControls,s.alternateBack);processLeadAlternateBackBlock32(path,s.alternateBack);
        multiply(path,s.backPostGain[1]);multiply(path,pow10ForAudio(.85f));
        processGainBlock32(path,s.outputGain[1]);processGainBlock32(path,s.polarityGain[1]);
    }
    processGainBlock32(paths[0].data(),s.pathFade[0]);processGainBlock32(paths[1].data(),s.pathFade[1]);
    for(unsigned i=0;i<32;++i)samples[i]=paths[0][i]+paths[1][i];
    if(s.currentPath==0&&s.requestedPath==1&&
        (std::fabs(s.pathFade[0].target-s.pathFade[0].current)<=1e-5f||s.pathFade[0].remainingSamples<=0.f)) {
        s.currentPath=1;s.pathTransition=0;setGainTarget(s.pathFade[1],s.fadeTiming,1.f);
    }
    if(s.currentPath==1&&s.requestedPath==0&&
        (std::fabs(s.pathFade[1].target-s.pathFade[1].current)<=1e-5f||s.pathFade[1].remainingSamples<=0.f)) {
        s.currentPath=0;s.pathTransition=0;setGainTarget(s.pathFade[0],s.fadeTiming,1.f);
    }
    // The enclosing combo's lead branch applies these two top-level gains.
    processGainBlock32(samples,s.shiftGain);processGainBlock32(samples,s.shiftPolarity);
}
}
