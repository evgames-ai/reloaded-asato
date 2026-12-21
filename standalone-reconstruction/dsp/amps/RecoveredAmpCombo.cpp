#include "RecoveredAmpCombo.hpp"
#include "RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
float f32(std::uint32_t word) noexcept {float value;std::memcpy(&value,&word,4);return value;}
void multiply(float* samples,float gain) noexcept {for(unsigned i=0;i<32;++i)samples[i]=gain*samples[i];}
void processClean(float* samples,D30MonoState& s) noexcept {
    multiply(samples,pow10ForAudio(-.75f));
    updateD30Condition(s.controls,d30ModelData(),s.neural);
    processD30NeuralBlock32(samples,samples,s.neural);
    multiply(samples,s.compensationGain);multiply(samples,pow10ForAudio(.05f));
    processGainBlock32(samples,s.outputGain);processGainBlock32(samples,s.polarityGain);
}
void processCrunch(float* samples,StarMonoState& s) noexcept {
    multiply(samples,pow10ForAudio(f32(0xbee66667)));
    updateStarCondition(s.controls,starModelData(),s.neural);
    processStarNeuralBlock32(samples,samples,s.neural);
    multiply(samples,s.compensationGain);multiply(samples,pow10ForAudio(f32(0x3e19999a)));
    processGainBlock32(samples,s.outputGain);processGainBlock32(samples,s.polarityGain);
}
bool completed(const GainState& s) noexcept {
    return std::fabs(s.target-s.current)<=1e-5f||s.remainingSamples<=0.f;
}
}
void prepareAmpCombo(float sampleRate,const D30Controls& clean,const StarControls& crunch,
    const LeadControls& lead,const std::array<float,3>& outputs,unsigned model,
    unsigned leadPath,AmpComboState& s) noexcept {
    s=AmpComboState{};s.fadeTiming.sampleRate=sampleRate;
    prepareD30Mono(sampleRate,clean,outputs[0],s.clean);
    prepareStarMono(sampleRate,crunch,outputs[1],s.crunch);
    prepareLeadMono(sampleRate,lead,outputs[2],leadPath,s.lead);
    s.currentModel=s.requestedModel=model<3?model:2;
    for(unsigned i=0;i<3;++i) {
        s.modelFade[i]={0.f,0.f,0.f};
        setGainTarget(s.modelFade[i],s.fadeTiming,i==s.currentModel?1.f:0.f);
        resetGainToTarget(s.modelFade[i]);
    }
}
void requestAmpComboModel(float nativeSelector,AmpComboState& s) noexcept {
    const unsigned next=unsigned(std::floor(std::fmax(0.f,std::fmin(2.f,nativeSelector))));
    if(s.modelTransition) {
        //140595c60 visits0→1/2,1→0/2,2→0/1 in order. Valid selector
        // states reduce to committing the previously requested model once.
        if(s.currentModel!=s.requestedModel) {
            s.currentModel=s.requestedModel;
            setGainTarget(s.modelFade[s.currentModel],s.fadeTiming,1.f);
        }
        s.modelTransition=0;
    }
    if(s.requestedModel!=next) {
        s.requestedModel=next;
        for(unsigned i=0;i<3;++i)if(i!=next)setGainTarget(s.modelFade[i],s.fadeTiming,0.f);
        s.modelTransition=1;
    }
}
void processAmpComboBlock32(float* samples,AmpComboState& s) noexcept {
    std::array<std::array<float,32>,3> models;
    for(unsigned i=0;i<3;++i) {
        std::memcpy(models[i].data(),samples,128);
        processRingDelayBlock32(models[i].data(),s.alignment[i]);
    }
    if(s.currentModel==0)processClean(models[0].data(),s.clean);
    if(s.currentModel==1)processCrunch(models[1].data(),s.crunch);
    if(s.currentModel==2)processLeadMonoBlock32(models[2].data(),s.lead);
    for(unsigned i=0;i<3;++i)processGainBlock32(models[i].data(),s.modelFade[i]);
    for(unsigned i=0;i<32;++i)samples[i]=((0.f+models[0][i])+models[1][i])+models[2][i];
    if(s.currentModel!=s.requestedModel&&completed(s.modelFade[s.currentModel])) {
        s.currentModel=s.requestedModel;s.modelTransition=0;
        setGainTarget(s.modelFade[s.currentModel],s.fadeTiming,1.f);
    }
}
}
