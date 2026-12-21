#include "RecoveredModChorus.hpp"
#include "RecoveredModClock.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include "../amps/RecoveredD30.hpp"
#include "../compressor/RecoveredCrtTanh.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::mod {
namespace {
float bits(std::uint32_t word) noexcept {float v;std::memcpy(&v,&word,4);return v;}
float curve(float x,const float* points,unsigned count) noexcept {
    for(unsigned i=1;i<count;++i)if(x<=points[2*i])
        return ((points[2*i+1]-points[2*i-1])/(points[2*i]-points[2*i-2]))*
            (x-points[2*i-2])+points[2*i-1];
    return points[2*count-1];
}
void setRampTarget(float value,ModBlockRamp& s) noexcept {
    if(value!=s.target){s.target=value;s.active=1;}
}
// 62b4c0. Its second target lives inside the depth ramp, not an independent
// depthSamples field. The third ramp is retained even though6071c0 never
// renders it, because these setters still change it.
void updateDelayTargets(ModChorusState& s) noexcept {
    if(s.negativeDelay==1){
        setRampTarget(0.f,s.baseRamp);s.baseRamp.current=s.baseRamp.target;s.baseRamp.active=0;
        setRampTarget(-1.f-s.depthRamp.target*.5f,s.thirdRamp);
    }else{
        setRampTarget((s.baseDelayMilliseconds*.001f)*48000.f,s.baseRamp);
        setRampTarget(0.f,s.thirdRamp);
        if(s.centeredDelay){
            setRampTarget(s.depthRamp.target-s.depthRamp.target*.5f,s.baseRamp);
            if(s.depthRamp.target<0.f)setRampTarget(0.f,s.baseRamp);
        }
    }
}
void processFilter(float* samples,RecoveredFilterState& s) noexcept {
    const auto& c=s.coefficients;
    for(unsigned i=0;i<32;++i){
        const float x=samples[i],y=x*c.b0+s.history[0];
        s.history[0]=(x*c.b1-y*c.a1)+s.history[1];s.history[1]=x*c.b2-y*c.a2;
        samples[i]=y;
    }
    for(unsigned i=0;i<32;++i)samples[i]=s.postScale*samples[i];
}
void updateMixTargets(ModChorusState& s) noexcept {
    if(s.mixMode==0){setModPairGain(s.chorusWetLevel,s.wet);setModPairGain(s.chorusDryLevel,s.dry);}
    else if(s.mixMode==1){setModPairGain(s.vibratoLevel,s.wet);setModPairGain(0.f,s.dry);}
}
}
float modRateHertz(float x) noexcept {
    static constexpr float points[]{0.f,.69f,.1f,1.04f,.5f,3.88f,.9f,6.99f,1.f,7.19f};
    return curve(x,points,5);
}
void renderModTriangleBlock32(float* output,ModTriangleState& s) noexcept {
    std::array<float,32> phases;
    for(unsigned i=0;i<32;++i){
        phases[i]=s.reportedPhase;const float next=s.phase+s.increment;
        s.phase=next-std::floor(next);s.reportedPhase=s.phase;
    }
    const auto& a=s.shape;
    for(unsigned i=0;i<32;++i){
        const float p=phases[i]<a[3]?phases[i]*a[4]:(phases[i]-a[3])*a[5]+.5f;
        const float up=std::fmin(1.f,std::fmax(-1.f,p*a[1]));
        const float down=std::fmin(1.f,std::fmax(-1.f,(1.f-p)*a[2]));
        const float wave=(down+up)-1.f;
        output[i]=(1.f-wave*2.f)*s.blend+wave;
    }
}
void setModPairGain(float value,ModPairGain& s) noexcept {
    if(value==s.target)return;
    s.previous=s.current;s.target=value;s.positiveStep=std::fabs(value-s.current)*s.factor;
    s.negativeStep=-s.positiveStep;
}
void advanceModPairGain(ModPairGain& s) noexcept {
    s.current=s.increment*16.f+s.current;
    const float delta=std::fmin(s.positiveStep,std::fmax(s.negativeStep,s.target-s.current));
    s.increment=delta*.0625f;
    if(std::fabs(s.increment)<1.e-6f){s.current=s.target;s.increment=0.f;}
}
void setModChorusOutput(float db,ModChorusState& s) noexcept {
    // Order of the three callbacks in607d30, including an intermediate mix
    // update after each change (important for ramp fields during automation).
    setModChorusLevel(6,db-3.f,s);setModChorusLevel(7,db-5.f,s);setModChorusLevel(8,db-6.f,s);
}
void setModChorusLevel(std::uint32_t id,float db,ModChorusState& s) noexcept {
    const float value=amps::pow10ForAudio(db*.05f);
    if(id==6)s.vibratoLevel=value;else if(id==7)s.chorusWetLevel=value;else if(id==8)s.chorusDryLevel=value;
    updateMixTargets(s);
}
void setModChorusMixMode(std::uint32_t mode,ModChorusState& s) noexcept {
    s.mixMode=mode;updateMixTargets(s);
}
void prepareModChorus(float fs,float rate,float intensity,float db,std::uint32_t mode,ModChorusState& s) noexcept {
    s=ModChorusState{};s.sampleRate=fs;s.nativeRate=rate;s.intensity=intensity;
    s.frequency=modRateHertz(rate);s.oscillator.increment=s.frequency/fs;
    s.baseRamp={.1f,bits(0x3fcbb7e4),bits(0x375b9c42),.5f,.5f,bits(0x35a0003e),0};
    s.depthRamp={2.f,bits(0x3da2f983),bits(0x398938ec),.5f,.5f,bits(0x35a0003e),0};
    s.thirdRamp={100.f,bits(0x3ad09b89),bits(0x3c53b1ea),.5f,.5f,bits(0x35a0003e),0};
    s.delay.capacities.fill(4096);s.delay.cursors.fill(0);
    s.highpass.sampleRate=s.highShelf.sampleRate=s.inputLowpass.sampleRate=s.outputLowpass.sampleRate=fs;
    setRecoveredFilter(s.highpass,RecoveredFilterType::highpassFirst,115.f,bits(0x3f35c28f),1.f,1.f);
    setRecoveredFilter(s.highShelf,RecoveredFilterType::highShelfFirst,800.f,.5f,amps::pow10ForAudio(bits(0xbe70a3d7)),1.f);
    setRecoveredFilter(s.inputLowpass,RecoveredFilterType::lowpassSecond,5900.f,bits(0x3f35c28f),1.f,1.f);
    setRecoveredFilter(s.outputLowpass,RecoveredFilterType::lowpassSecond,5900.f,bits(0x3f35c28f),1.f,amps::pow10ForAudio(-.1f));
    s.shapeScale=1.f/((compressor::crtTanh(2.5f)*bits(0x3dccccd0))*.4f+.9f);
    s.saturationBaseline=compressor::crtTanh(bits(0x3f05a1cb));
    s.wet.factor=s.dry.factor=bits(0x3bda740e);
    s.mixMode=mode;setModChorusOutput(db,s);
    s.wet.current=s.wet.target;s.dry.current=s.dry.target;
}
namespace {
void processModChorusAudioBlock32(float* samples,ModChorusState& s) noexcept {
    const std::array<float,6> baseChorus{{0.f,bits(0x40c28f5c),.5f,5.5f,1.f,bits(0x409a8f5c)}};
    const std::array<float,6> depthChorus{{0.f,.0625f,.5f,1.375f,1.f,bits(0x402ea7f0)}};
    const std::array<float,6> baseOther{{0.f,bits(0x4124f5c3),.5f,bits(0x4114f5c3),1.f,bits(0x410147ae)}};
    const std::array<float,6> depthOther{{0.f,bits(0x3da9fbe7),.5f,bits(0x40140831),1.f,bits(0x4096b852)}};
    if(s.algorithm<=1){
        s.baseDelayMilliseconds=curve(s.intensity,s.algorithm?baseOther.data():baseChorus.data(),3);updateDelayTargets(s);
        s.depthDelayMilliseconds=curve(s.intensity,s.algorithm?depthOther.data():depthChorus.data(),3);
        setRampTarget((s.depthDelayMilliseconds*.001f)*48000.f,s.depthRamp);updateDelayTargets(s);
    }
    std::array<float,32> dry,controls,base,depth;
    std::memcpy(dry.data(),samples,128);renderModTriangleBlock32(controls.data(),s.oscillator);
    renderModBlockRamp32(base.data(),s.baseRamp);renderModBlockRamp32(depth.data(),s.depthRamp);
    for(unsigned i=0;i<32;++i){
        const float t=(1.f-(controls[i]*.13f+.87f)*controls[i])*2.f-1.f;
        const float clipped=std::fmin(.9f,std::fmax(-.9f,t));
        const float excess=(t-clipped)*bits(0x411ffffe);
        const float shaped=compressor::crtTanh(excess*2.5f);
        controls[i]=-base[i]-(((shaped*.4f)*bits(0x3dccccd0)+clipped)*s.shapeScale+1.f)*.5f*depth[i];
    }
    processFilter(samples,s.inputLowpass);
    for(unsigned i=0;i<32;++i){
        const float half=.5f*samples[i],arg=8.f*half+bits(0x3f05a1cb);
        samples[i]=(amps::conditionerTanh(arg)+half)-s.saturationBaseline;
    }
    processModDelayBlock32(samples,controls.data(),s.ring.data(),s.delay);
    processFilter(samples,s.outputLowpass);processFilter(samples,s.highShelf);processFilter(samples,s.highpass);
    advanceModPairGain(s.wet);advanceModPairGain(s.dry);
    float wet=s.wet.current,dryLevel=s.dry.current;
    for(unsigned i=0;i<32;i+=2){
        const float a=dryLevel*dry[i],b=dryLevel*dry[i+1];dryLevel+=s.dry.increment;
        samples[i]=wet*samples[i]+a;samples[i+1]=wet*samples[i+1]+b;wet+=s.wet.increment;
    }
}
}
void processModChorusBlock32(float* samples,ModChorusState& s) noexcept {
    s.clockSamples+=32;
    //5f1fc0 rebases the free-running clock after its24-bit counter fills.
    // Its independent absolute-time anchor never enters the unsynced LFO.
    if(s.clockSamples>0x00ffffffu)s.clockSamples=0;
    s.oscillator.reportedPhase=s.oscillator.phase;
    s.frequency=modRateHertz(s.nativeRate);s.oscillator.increment=s.frequency/s.sampleRate;
    processModChorusAudioBlock32(samples,s);
}
void processModChorusClockedBlock32(float* samples,ModChorusState& s,
                                  ModClockState& clock,const ModSourceClock* source) noexcept {
    clock.phase=s.oscillator.phase;
    applyModClockContext32(clock,source);
    s.clockSamples=std::uint32_t(clock.timer.offsetFrames);
    s.oscillator.phase=clock.phase;s.oscillator.reportedPhase=s.oscillator.phase;
    s.frequency=modRateHertz(s.nativeRate);setModClockFreeHertz(clock,s.frequency);
    s.oscillator.increment=clock.increment;
    processModChorusAudioBlock32(samples,s);
    clock.phase=s.oscillator.phase;
}
}
