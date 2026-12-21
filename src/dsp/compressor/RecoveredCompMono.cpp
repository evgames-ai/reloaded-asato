#include "RecoveredCompMono.hpp"
#include "../RecoveredFilterCoefficients.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../amps/mac/RecoveredMacGainControls.hpp"
#endif
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace reloaded::dsp::compressor {
namespace {
float bits(std::uint32_t word) noexcept {float value;std::memcpy(&value,&word,4);return value;}
float clamp01(float value) noexcept {return std::fmax(0.f,std::fmin(1.f,value));}
void scale(float* x,float gain) noexcept {for(unsigned i=0;i<32;++i)x[i]=gain*x[i];}
bool finished(const GainState& s) noexcept {
    return std::fabs(s.target-s.current)<=1.e-5f || s.remainingSamples<=0.f;
}
void copyCoefficients(Biquad32State& state,const EqBiquadCoefficients& c) noexcept {
    state.b0=c.b0;state.b1=c.b1;state.b2=c.b2;state.a1=c.a1;state.a2=c.a2;
}
bool shelf(bool upper,float decibels,CompMonoState& s,CompNeuralBackendContext* backend) noexcept {
    if(upper)s.upperGainDb=decibels;else s.lowerGainDb=decibels;
    const float amplitude=amps::pow10ForAudio(decibels*.05f);
    auto& state=upper?s.wet.upperShelf:s.wet.lowerShelf;
    const auto type=upper?RecoveredFilterType::highShelfSecond:RecoveredFilterType::lowShelfSecond;
    if(!backend||backend->profile==CompNeuralProfile::windowsPe){
        copyCoefficients(state,makeRecoveredFilterCoefficients(type,1000.f,.7f,amplitude,s.wet.shelfTiming.sampleRate));
        return true;
    }
    return updateMacCompFilterCoefficients(type,s.wet.shelfTiming.sampleRate,1000.f,.7f,amplitude,state,*backend);
}
float curve(float x,const float* pairs,unsigned count) noexcept {
    for(unsigned i=1;i<count;++i)if(x<=pairs[i*2])
        return ((pairs[i*2+1]-pairs[(i-1)*2+1])/(pairs[i*2]-pairs[(i-1)*2]))*
            (x-pairs[(i-1)*2])+pairs[(i-1)*2+1];
    return 0.f;
}
void setTone(float value,Tone32State& t) noexcept {
    static constexpr float pairs[]{0.f,0.f,.01f,.01f,.05f,.05f,.1f,.1f,.2f,.2f,.3f,.3f,
        .4f,.4f,.5f,.5f,.6f,.6f,.7f,.7f,.8f,.8f,.9f,.9f,1.f,1.f};
    const float next=curve(value,pairs,13);
    if(next!=t.control){t.control=next;t.dirty=1;}
}
void deliverWet(unsigned id,float value,CompMonoState& s) noexcept {
    switch(id){
        case 0:amps::setAmpParameterTarget(s.compressionParameter,value);break;
        case 1:{
            static constexpr float up[]{0.f,-6.f,.5f,0.f,1.f,6.f};
            static constexpr float down[]{0.f,6.f,.5f,0.f,1.f,-6.f};
            amps::setAmpParameterTarget(s.upperGainParameter,curve(value,up,3));
            amps::setAmpParameterTarget(s.lowerGainParameter,curve(value,down,3));break;
        }
        case 2:amps::setAmpParameterTarget(s.toneParameter,value);break;
        case 3:requestCompEqBypass(std::round(value)<=0.f,s.wet);break;
        case 4:{
            s.blend=clamp01(value);
            setGainTarget(s.blendDry,s.blendTiming,1.f-s.blend);
            setGainTarget(s.blendWet,s.blendTiming,s.blend);break;
        }
    }
}
void deliverPublic(unsigned id,float value,CompMonoState& s) noexcept {
    switch(id){
        case 0:s.controls.compression=value;amps::setAmpParameterTarget(s.wetParameters[0],value);break;
        case 1:s.controls.eq=value;amps::setAmpParameterTarget(s.wetParameters[1],value);break;
        case 2:s.controls.volume=value;amps::setAmpParameterTarget(s.wetParameters[2],clamp01(value)*.99f);break;
        case 3:s.controls.blend=value;amps::setAmpParameterTarget(s.wetParameters[4],value);break;
        case 4:s.controls.bypass=value;requestCompMonoBypass(value,s);break;
    }
}
void initRamp(amps::AmpParameterRamp& p,float value,unsigned steps=0,unsigned mode=0) noexcept {
    p={};p.target=p.current=value;p.steps=steps;p.mode=mode;p.dirty=0;
}
void prepareTone(float rate,Tone32State& t) noexcept {
    // 5f8480 fixes R1=1,R2=1e6,R3=1e7,C=1e-9;14218af70 sets
    // terms0..2 and5f9780 recomputes terms3..6 with its own float reciprocal.
    const float r1=1.f,r2=1.e6f,r3=1.e7f,c=1.e-9f,reciprocal=1.f/r3;
    const std::array<float,4> physical{{r1,r2,r3,c}};
    std::memcpy(t.opaquePrefix.data(),physical.data(),sizeof(physical));
    const double doubleRate=rate;std::memcpy(t.opaqueMiddle.data()+4,&doubleRate,8);
    auto& a=t.circuitTerms;
    a[0]=r1/r2+1.f;a[1]=reciprocal*r1;a[2]=reciprocal*r2;
    const float term=(reciprocal*r1+1.f)*c;
    a[3]=float(double(r1*c)*double(rate));
    a[4]=float((double(term)*double(rate)+double(reciprocal))*double(r2));
    a[5]=float(double(-(r2*term))*double(rate));
    a[6]=float(double(-(r2*c))*double(rate));
    t.mode=0;t.control=.5f;t.dirty=0xffffffffu;t.previousInput=t.previousOutput=0.f;
}
// Preserve the current OWN preparation policy first, including its opaque
// carriers, terms0..2 and reset fields. Only explicit Mac preparation replaces
// four supplied-value rate terms; failure propagates without PE fallback.
bool prepareTone(float rate,Tone32State& t,CompNeuralBackendContext* backend) noexcept {
    prepareTone(rate,t);
    return !backend||prepareCompToneRateWithBackend(rate,t,*backend);
}
bool admitted(CompNeuralBackendContext& c) noexcept {
    if(compNeuralBackendSupported(c))return true;
    c.supported=false;return false;
}
// Only the four conditional, post-audio +1 rearms use this dispatch.
// Public/request/prepare/cold setters keep their existing PE/OWN policy.
// Flags and audio before a rejected helper are intentionally not rolled back.
bool rearmProcessingGain(GainState& state,const GainTiming& timing,
                         CompNeuralBackendContext* backend) noexcept {
    if(!backend){setGainTarget(state,timing,1.f);return true;}
    if(!admitted(*backend))return false;
    if(backend->profile==CompNeuralProfile::windowsPe){
        setGainTarget(state,timing,1.f);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(backend->profile==CompNeuralProfile::experimentalMacNeural){
        switch(amps::mac::setMacGainLinearTarget(state,timing,1.f)){
            case amps::mac::GainControlUpdate::unchanged:
            case amps::mac::GainControlUpdate::updated:return true;
            case amps::mac::GainControlUpdate::rejected:break;
        }
    }
#endif
    backend->supported=false;return false;
}
bool controlDomain(const CompMonoControls& c,CompNeuralBackendContext& backend) noexcept {
    if(backend.profile==CompNeuralProfile::windowsPe)return true;
    for(float value:{c.compression,c.eq,c.volume,c.blend,c.bypass})
        if(!std::isfinite(value)){backend.supported=false;return false;}
    return true;
}
bool refreshNeural(float compression,CompState& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return updateCompConditionWithBackend(compression,state,*backend);
    updateCompCondition(compression,compModelData(),state);return true;
}
bool processNeural(float* samples,CompState& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return processCompNeuralWithBackend(samples,samples,state,*backend);
    processCompNeuralBlock32(samples,samples,state);return true;
}
bool processBiquad(float* samples,Biquad32State& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return processCompBiquadWithBackend(samples,state,*backend);
    processCompBiquadBlock32(samples,state);return true;
}
bool processTone(const float* input,float* output,Tone32State& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return processCompToneWithBackend(input,output,state,*backend);
    processCompToneBlock32(input,output,state);return true;
}
bool processGain(float* samples,GainState& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return processCompGainWithBackend(samples,state,*backend);
    processGainBlock32(samples,state);return true;
}
bool prepareNeural(float compression,CompState& state,CompNeuralBackendContext* backend) noexcept {
    if(backend)return prepareCompNeuralWithBackend(compression,state,*backend);
    prepareComp(compression,state);return true;
}
}

void requestCompEqBypass(bool bypass,CompWetState& s) noexcept {
    if(s.eqBypassPending){
        if(s.eqBypassCurrent&&!s.eqBypassRequested){s.eqBypassCurrent=0;s.eqBypassPending=0;setGainTarget(s.filteredFade,s.eqFadeTiming,1.f);}
        if(!s.eqBypassCurrent&&s.eqBypassRequested){s.eqBypassCurrent=s.eqBypassRequested;s.eqBypassPending=0;setGainTarget(s.dryFade,s.eqFadeTiming,1.f);}
        s.eqBypassPending=0;
    }
    const unsigned next=bypass?1u:0u;
    if(next==s.eqBypassRequested)return;
    s.eqBypassRequested=next;
    if(s.eqBypassCurrent){if(!next)setGainTarget(s.dryFade,s.eqFadeTiming,0.f);}
    if(!s.eqBypassCurrent&&next)setGainTarget(s.filteredFade,s.eqFadeTiming,0.f);
    s.eqBypassPending=1;
}

void requestCompMonoBypass(float value,CompMonoState& s) noexcept {
    // 5f7cb0: round the native boolean, invert, compare signed>0.
    const unsigned next=1-int(std::round(value))>0?1u:0u;
    if(s.pending){
        if(s.currentPath==0&&s.requestedPath==1){s.currentPath=1;setGainTarget(s.compressedFade,s.fadeTiming,1.f);}
        if(s.currentPath==1&&s.requestedPath==0){s.currentPath=0;setGainTarget(s.bypassFade,s.fadeTiming,1.f);}
        s.pending=0;
    }
    if(next==s.requestedPath)return;
    s.requestedPath=next;
    if(next==0&&s.currentPath==1)setGainTarget(s.compressedFade,s.fadeTiming,0.f);
    if(s.requestedPath==1&&s.currentPath==0)setGainTarget(s.bypassFade,s.fadeTiming,0.f);
    s.pending=1;
}

static bool processCompWetBlock32Impl(float* samples,CompWetState& s,CompNeuralBackendContext* backend) noexcept {
    if(!refreshNeural(s.compression,s.neural,backend)||!processNeural(samples,s.neural,backend))return false;
    if(!processBiquad(samples,s.highpass,backend))return false;
    scale(samples,s.highpassScale);scale(samples,s.highpassAfterScale);
    if(!processBiquad(samples,s.upperShelf,backend))return false;
    scale(samples,s.upperScale);if(!processGain(samples,s.upperLevel,backend))return false;
    if(!processBiquad(samples,s.lowerShelf,backend))return false;
    scale(samples,s.lowerScale);if(!processGain(samples,s.lowerLevel,backend))return false;
    std::array<float,32> dry;std::memcpy(dry.data(),samples,128);
    if(!processBiquad(samples,s.lowpass,backend))return false;
    scale(samples,s.lowpassScale);scale(samples,s.lowpassAfterScale);
    processRingDelayBlock32(dry.data(),s.eqAlignment);
    if(!processGain(dry.data(),s.dryFade,backend)||!processGain(samples,s.filteredFade,backend))return false;
    for(unsigned i=0;i<32;++i)samples[i]=dry[i]+samples[i];
    if(s.eqBypassCurrent){
        if(!s.eqBypassRequested&&finished(s.dryFade)){
            s.eqBypassCurrent=0;s.eqBypassPending=0;if(!rearmProcessingGain(s.filteredFade,s.eqFadeTiming,backend))return false;
        }
    }
    if(!s.eqBypassCurrent&&s.eqBypassRequested&&finished(s.filteredFade)){
        s.eqBypassCurrent=s.eqBypassRequested;s.eqBypassPending=0;if(!rearmProcessingGain(s.dryFade,s.eqFadeTiming,backend))return false;
    }
    if(!processTone(samples,samples,s.tone,backend))return false;
    scale(samples,s.fixedLevel);
    return true;
}
void processCompWetBlock32(float* samples,CompWetState& s) noexcept {(void)processCompWetBlock32Impl(samples,s,nullptr);}
bool processCompWetBlock32(float* samples,CompWetState& s,CompNeuralBackendContext& backend) noexcept {
    return admitted(backend)&&processCompWetBlock32Impl(samples,s,&backend);
}

static bool processCompMonoAudioBlock32Impl(float* samples,CompMonoState& s,CompNeuralBackendContext* backend) noexcept {
    std::array<std::array<float,32>,2> paths;
    std::memcpy(paths[0].data(),samples,128);std::memcpy(paths[1].data(),samples,128);
    processRingDelayBlock32(paths[s.alignmentPath].data(),s.alignment);
    if(s.currentPath==0){
        if(!processGain(paths[0].data(),s.bypassMagnitude,backend)
           ||!processGain(paths[0].data(),s.bypassPolarity,backend))return false;
    }
    if(s.currentPath==1){
        auto dry=paths[1];processRingDelayBlock32(dry.data(),s.blendAlignment);
        scale(paths[1].data(),s.wetInputLevel);
        if(!processCompWetBlock32Impl(paths[1].data(),s.wet,backend))return false;
        if(!processGain(dry.data(),s.blendDry,backend)||!processGain(paths[1].data(),s.blendWet,backend))return false;
        for(unsigned i=0;i<32;++i)paths[1][i]=dry[i]+paths[1][i];
    }
    if(!processGain(paths[0].data(),s.bypassFade,backend)
       ||!processGain(paths[1].data(),s.compressedFade,backend))return false;
    for(unsigned i=0;i<32;++i)samples[i]=paths[0][i]+paths[1][i];
    if(s.currentPath==0&&s.requestedPath==1&&finished(s.bypassFade)){
        s.currentPath=1;s.pending=0;if(!rearmProcessingGain(s.compressedFade,s.fadeTiming,backend))return false;
    }
    if(s.currentPath==1&&s.requestedPath==0&&finished(s.compressedFade)){
        s.currentPath=0;s.pending=0;if(!rearmProcessingGain(s.bypassFade,s.fadeTiming,backend))return false;
    }
    return true;
}
void processCompMonoAudioBlock32(float* samples,CompMonoState& s) noexcept {(void)processCompMonoAudioBlock32Impl(samples,s,nullptr);}
bool processCompMonoAudioBlock32(float* samples,CompMonoState& s,CompNeuralBackendContext& backend) noexcept {
    return admitted(backend)&&processCompMonoAudioBlock32Impl(samples,s,&backend);
}

void setCompMonoParameter(CompMonoParameter id,float value,CompMonoState& s) noexcept {
    const auto index=static_cast<unsigned>(id);if(index<5)amps::setAmpParameterTarget(s.parameters[index],value);
}
void setCompMonoControls(const CompMonoControls& c,CompMonoState& s) noexcept {
    const std::array<float,5> values{{c.compression,c.eq,c.volume,c.blend,c.bypass}};
    for(unsigned i=0;i<5;++i)amps::setAmpParameterTarget(s.parameters[i],values[i]);
}
static bool advanceCompMonoParametersImpl(CompMonoState& s,CompNeuralBackendContext* backend) noexcept {
    float value;
    for(unsigned i=0;i<5;++i)if(amps::advanceAmpParameterBlock(s.parameters[i],value))deliverPublic(i,value,s);
    // The two untouched private dry-Gain parameters have no external binding.
    for(unsigned i=0;i<5;++i)if(amps::advanceAmpParameterBlock(s.wetParameters[i],value))deliverWet(i,value,s);
    if(amps::advanceAmpParameterBlock(s.compressionParameter,value))s.wet.compression=value;
    if(!refreshNeural(s.wet.compression,s.wet.neural,backend))return false;
    if(amps::advanceAmpParameterBlock(s.upperGainParameter,value)&&!shelf(true,value,s,backend))return false;
    if(amps::advanceAmpParameterBlock(s.lowerGainParameter,value)&&!shelf(false,value,s,backend))return false;
    if(amps::advanceAmpParameterBlock(s.toneParameter,value))setTone(value,s.wet.tone);
    return true;
}
void advanceCompMonoParameters(CompMonoState& s) noexcept {(void)advanceCompMonoParametersImpl(s,nullptr);}
bool advanceCompMonoParameters(CompMonoState& s,CompNeuralBackendContext& backend) noexcept {
    return admitted(backend)&&advanceCompMonoParametersImpl(s,&backend);
}
void processCompMonoBlock32(float* samples,CompMonoState& s) noexcept {
    advanceCompMonoParameters(s);processCompMonoAudioBlock32(samples,s);
}
bool processCompMonoBlock32(float* samples,CompMonoState& s,CompNeuralBackendContext& backend) noexcept {
    return advanceCompMonoParameters(s,backend)&&processCompMonoAudioBlock32(samples,s,backend);
}

static bool prepareCompMonoImpl(float rate,const CompMonoControls& controls,CompMonoState& s,CompNeuralBackendContext* backend) noexcept {
    const auto c=controls;
    s=CompMonoState{};s.controls=c;
    s.wet.shelfTiming.sampleRate=s.wet.eqFadeTiming.sampleRate=rate;
    s.bypassMagnitudeTiming.sampleRate=s.bypassPolarityTiming.sampleRate=rate;
    s.blendTiming.sampleRate=s.fadeTiming.sampleRate=rate;
    s.wet.fixedLevel=amps::pow10ForAudio(bits(0x3eab851f));
    s.wetInputLevel=amps::pow10ForAudio(bits(0xbdc28f5c));
    copyCoefficients(s.wet.lowpass,makeRecoveredFilterCoefficients(RecoveredFilterType::lowpassFirst,5500.f,.5f,1.f,rate));
    if(!prepareTone(rate,s.wet.tone,backend))return false;
    initRamp(s.compressionParameter,.5f);
    initRamp(s.toneParameter,.5f,48);
    initRamp(s.upperGainParameter,0.f,72);
    initRamp(s.lowerGainParameter,0.f,72);
    for(unsigned i=0;i<5;++i)initRamp(s.wetParameters[i],i==3?0.f:.5f,0,i==3?2:0);
    const std::array<float,5> values{{c.compression,c.eq,c.volume,c.blend,c.bypass}};
    for(unsigned i=0;i<5;++i){initRamp(s.parameters[i],values[i],0,i==4?2:0);deliverPublic(i,values[i],s);}
    // Preparation snaps each nested handler in the same order as5fb8b0.
    float value=0.f;
    for(unsigned i=0;i<5;++i){
        amps::resetAmpParameterToTarget(s.wetParameters[i],value);deliverWet(i,value,s);
    }
    amps::resetAmpParameterToTarget(s.compressionParameter,value);s.wet.compression=value;
    if(!prepareNeural(s.wet.compression,s.wet.neural,backend))return false;
    if(backend&&backend->profile==CompNeuralProfile::experimentalMacNeural){
        if(!updateMacCompFilterCoefficients(RecoveredFilterType::highpassFirst,rate,20.f,.5f,1.f,
                                            s.wet.highpass,*backend))return false;
    }else{
        copyCoefficients(s.wet.highpass,makeRecoveredFilterCoefficients(RecoveredFilterType::highpassFirst,20.f,.5f,1.f,rate));
    }
    amps::resetAmpParameterToTarget(s.upperGainParameter,value);if(!shelf(true,value,s,backend))return false;
    amps::resetAmpParameterToTarget(s.lowerGainParameter,value);if(!shelf(false,value,s,backend))return false;
    amps::resetAmpParameterToTarget(s.toneParameter,value);setTone(value,s.wet.tone);
    resetGainToTarget(s.blendDry);resetGainToTarget(s.blendWet);
    s.wet.eqBypassCurrent=s.wet.eqBypassRequested;s.wet.eqBypassPending=0;
    s.wet.filteredFade={s.wet.eqBypassCurrent?0.f:1.f,s.wet.eqBypassCurrent?0.f:1.f,0.f};
    s.wet.dryFade={s.wet.eqBypassCurrent?1.f:0.f,s.wet.eqBypassCurrent?1.f:0.f,0.f};
    s.currentPath=s.requestedPath;s.pending=0;
    s.bypassFade={s.currentPath==0?1.f:0.f,s.currentPath==0?1.f:0.f,0.f};
    s.compressedFade={s.currentPath==1?1.f:0.f,s.currentPath==1?1.f:0.f,0.f};
    return true;
}
void prepareCompMono(float rate,const CompMonoControls& controls,CompMonoState& s) noexcept {
    (void)prepareCompMonoImpl(rate,controls,s,nullptr);
}
bool prepareCompMono(float rate,const CompMonoControls& controls,CompMonoState& s,
                     CompNeuralProfile profile,CompNeuralBackendContext& backend) noexcept {
    if(!beginCompNeuralPrepare(profile,rate,backend)||!controlDomain(controls,backend))return false;
    return prepareCompMonoImpl(rate,controls,s,&backend);
}
bool setCompMonoParameter(CompMonoParameter id,float value,CompMonoState& s,CompNeuralBackendContext& backend) noexcept {
    if(!admitted(backend))return false;
    if(backend.profile==CompNeuralProfile::experimentalMacNeural
       &&(!std::isfinite(value)||static_cast<unsigned>(id)>=5u)){backend.supported=false;return false;}
    setCompMonoParameter(id,value,s);return true;
}
bool setCompMonoControls(const CompMonoControls& c,CompMonoState& s,CompNeuralBackendContext& backend) noexcept {
    if(!admitted(backend)||!controlDomain(c,backend))return false;
    setCompMonoControls(c,s);return true;
}
}
