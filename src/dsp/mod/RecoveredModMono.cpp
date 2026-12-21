#include "RecoveredModMono.hpp"
#include "mac/RecoveredMacModChorusLifecycle.hpp"
#include "mac/RecoveredMacModTremoloClock.hpp"
#include "mac/RecoveredMacModTremoloMorph.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../amps/mac/RecoveredMacMonoGain.hpp"
#include "../amps/mac/RecoveredMacGainControls.hpp"
#include "mac/RecoveredMacModTremoloControls.hpp"
#endif
#include "../amps/RecoveredAmpPower.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::mod {
namespace {
bool setModTarget(GainState& state,const GainTiming& timing,float target,bool useMac) noexcept {
    if(!useMac){setGainTarget(state,timing,target);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    return amps::mac::setMacGainLinearTarget(state,timing,target)
        !=amps::mac::GainControlUpdate::rejected;
#else
    return false;
#endif
}
bool setModDecibels(GainState& state,const GainTiming& timing,float db,bool useMac) noexcept {
    if(!useMac){setGainTarget(state,timing,amps::pow10ForAudio(db*.05f));return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    return amps::mac::setMacGainDecibels(state,timing,db)
        !=amps::mac::GainControlUpdate::rejected;
#else
    return false;
#endif
}
bool setModPolarity(GainState& state,const GainTiming& timing,float value,bool useMac) noexcept {
    if(!useMac){setGainTarget(state,timing,std::round(value)>0.f?-1.f:1.f);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    return amps::mac::setMacGainPolarity(state,timing,value)
        !=amps::mac::GainControlUpdate::rejected;
#else
    return false;
#endif
}
bool requestBypassImpl(float,ModMonoState&,bool useMac) noexcept;
bool finiteBlock(const float* samples) noexcept {
    if(!samples)return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return false;
    return true;
}
bool gainReady(const GainState& gain,bool normalized) noexcept {
    return std::isfinite(gain.current)&&std::isfinite(gain.target)
        &&std::isfinite(gain.remainingSamples)
        &&!(gain.remainingSamples>0.f&&gain.remainingSamples<32.f)
        &&(!normalized||(gain.current>=0.f&&gain.current<=1.f
                         &&gain.target>=0.f&&gain.target<=1.f));
}
bool macEntryGainsReady(const ModMonoState& s) noexcept {
    if(s.currentModel>1u||s.requestedModel>1u||s.alignmentPath>1u)return false;
    if(!gainReady(s.modelFade[0],true)||!gainReady(s.modelFade[1],true)
       ||!gainReady(s.processedFade,true)||!gainReady(s.bypassFade,true))return false;
    // Output/polarity belong to the current Tremolo branch. A dormant gain
    // does not impose floating-point admission on the Chorus/Vibrato route.
    return s.currentModel!=0u||(gainReady(s.output,false)&&gainReady(s.polarity,false));
}
bool processModGain32(float* samples,GainState& gain,bool useMac,bool normalized) noexcept {
    if(!useMac){processGainBlock32(samples,gain);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    if(!gainReady(gain,normalized)||!finiteBlock(samples))return false;
    const float difference=gain.target-gain.current;
    if(!std::isfinite(difference))return false;
    constexpr float epsilon=0x1.4f8b58p-17f;
    if(std::fabs(difference)>epsilon&&gain.remainingSamples>0.f) {
        const float scaled=difference*32.f;
        const float delta=scaled/gain.remainingSamples;
        const float next=gain.current+delta;
        if(!std::isfinite(scaled)||!std::isfinite(delta)||!std::isfinite(next))return false;
    }
    auto next=gain;std::array<float,32> audio;
    std::memcpy(audio.data(),samples,sizeof(audio));
    amps::mac::processMonoGainBlock32(audio.data(),next);
    if(!finiteBlock(audio.data())||!std::isfinite(next.current)
       ||!std::isfinite(next.target)||!std::isfinite(next.remainingSamples))return false;
    gain=next;std::memcpy(samples,audio.data(),sizeof(audio));return true;
#else
    (void)samples;(void)gain;(void)normalized;return false;
#endif
}
bool finished(const GainState& s) noexcept {return std::fabs(s.target-s.current)<=1.e-5f||s.remainingSamples<=0.f;}
bool selectModel(float value,ModMonoState& s,bool useMac) noexcept {
    if(useMac&&(!std::isfinite(value)||value<0.f||value>2.f))return false;
    const unsigned mode=unsigned(std::round(value)),next=mode<1?mode:1;
    if(s.modelPending){
        if(s.currentModel==0&&s.requestedModel==1){s.currentModel=1;if(!setModTarget(s.modelFade[1],s.modelFadeTiming,1.f,useMac))return false;}
        if(s.currentModel==1&&s.requestedModel==0){s.currentModel=0;if(!setModTarget(s.modelFade[0],s.modelFadeTiming,1.f,useMac))return false;}
        s.modelPending=0;
    }
    if(next!=s.requestedModel){
        s.requestedModel=next;
        if(!next&&s.currentModel==1&&!setModTarget(s.modelFade[1],s.modelFadeTiming,0.f,useMac))return false;
        if(next==1&&s.currentModel==0&&!setModTarget(s.modelFade[0],s.modelFadeTiming,0.f,useMac))return false;
        s.modelPending=1;
    }
    return true;
}
void init(amps::AmpParameterRamp& p,float value,unsigned mode=0) noexcept {
    p={};p.target=p.current=value;p.mode=mode;p.dirty=0;
}
bool deliverPublic(unsigned id,float value,ModMonoState& s,bool useMac) noexcept {
    switch(id){
        case 0:return requestBypassImpl(value,s,useMac);
        case 1:{
            float hertz;
            if(useMac){
#if defined(__APPLE__) && defined(__aarch64__)
                if(!mac::mapMacModTremoloRate(value,hertz))return false;
#else
                return false;
#endif
            }else hertz=modRateHertz(value);
            s.tremolo.nativeRate=value;amps::setAmpParameterTarget(s.tremoloParameters[0],hertz);
            amps::setAmpParameterTarget(s.chorusParameters[0],value);break;
        }
        case 2:
            if(useMac){
                if(!std::isfinite(value)||value<0.f||value>1.f)return false;
                amps::setAmpParameterTarget(s.tremoloParameters[1],value);
                amps::setAmpParameterTarget(s.chorusParameters[1],value);
            }break;
        case 3:
            if(useMac){
                if(!std::isfinite(value)||value<0.f||value>13.f)return false;
                const float privateNote=value+7.f;
                amps::setAmpParameterTarget(s.tremoloParameters[2],privateNote);
                amps::setAmpParameterTarget(s.chorusParameters[2],privateNote);
            }break;
        case 4:amps::setAmpParameterTarget(s.tremoloParameters[3],value);amps::setAmpParameterTarget(s.chorusParameters[3],value);break;
        case 5:{if(!selectModel(value,s,useMac))return false;const unsigned mode=unsigned(std::round(value));
            amps::setAmpParameterTarget(s.chorusParameters[5],mode!=(mode<1?mode:1)?1.f:0.f);break;}
        case 6:amps::setAmpParameterTarget(s.gainParameters[0],value);
            amps::setAmpParameterTarget(s.chorusParameters[6],value-3.f);
            amps::setAmpParameterTarget(s.chorusParameters[7],value-5.f);
            amps::setAmpParameterTarget(s.chorusParameters[8],value-6.f);break;
    }
    return true;
}
}
void requestModMode(float value,ModMonoState& s) noexcept {
    (void)selectModel(value,s,false);const unsigned mode=unsigned(std::round(value));
    //6065e0 changes the mix mode, not algorithm6065b0.
    setModChorusMixMode(mode!=(mode<1?mode:1)?1u:0u,s.chorus);
}
bool requestModModeMac(float value,ModMonoState& s) noexcept {
    if(!selectModel(value,s,true))return false;
    const unsigned mode=unsigned(std::round(value));
    // Cold outer selection does not access an unprepared Mac C sidecar.
    // Its actual C mix is seeded/delivered separately by the existing caller.
    setModChorusMixMode(mode!=(mode<1?mode:1)?1u:0u,s.chorus);return true;
}
namespace {
bool requestBypassImpl(float value,ModMonoState& s,bool useMac) noexcept {
    if(useMac&&!std::isfinite(value))return false;
    if(s.bypassPending){
        if(s.currentBypass&&!s.requestedBypass){s.currentBypass=0;s.bypassPending=0;if(!setModTarget(s.processedFade,s.bypassFadeTiming,1.f,useMac))return false;}
        if(!s.currentBypass&&s.requestedBypass){s.currentBypass=s.requestedBypass;s.bypassPending=0;if(!setModTarget(s.bypassFade,s.bypassFadeTiming,1.f,useMac))return false;}
        s.bypassPending=0;
    }
    const unsigned next=std::round(value)>0.f?1u:0u;
    if(next==s.requestedBypass)return true;s.requestedBypass=next;
    if(s.currentBypass&&!next&&!setModTarget(s.bypassFade,s.bypassFadeTiming,0.f,useMac))return false;
    if(!s.currentBypass&&next&&!setModTarget(s.processedFade,s.bypassFadeTiming,0.f,useMac))return false;
    s.bypassPending=1;
    return true;
}
}
void requestModBypass(float value,ModMonoState& s) noexcept {(void)requestBypassImpl(value,s,false);}
bool requestModBypassMac(float value,ModMonoState& s) noexcept {return requestBypassImpl(value,s,true);}
void setModMonoParameter(ModMonoParameter id,float value,ModMonoState& s) noexcept {
    switch(id){
        case ModMonoParameter::rate:s.controls.rate=value;break;
        case ModMonoParameter::intensity:s.controls.intensity=value;break;
        case ModMonoParameter::mode:s.controls.mode=value;break;
        case ModMonoParameter::outputDb:s.controls.outputDb=value;break;
        case ModMonoParameter::bypass:s.controls.bypass=value;break;
        case ModMonoParameter::sync:case ModMonoParameter::note:break;
    }
    amps::setAmpParameterTarget(s.publicParameters[static_cast<unsigned>(id)],value);
}
void setModMonoControls(const ModMonoControls& controls,ModMonoState& s) noexcept {
    const auto c=controls;
    // Registry order (sync and note omitted here as fixed0/6).
    setModMonoParameter(ModMonoParameter::bypass,c.bypass,s);setModMonoParameter(ModMonoParameter::rate,c.rate,s);
    setModMonoParameter(ModMonoParameter::intensity,c.intensity,s);setModMonoParameter(ModMonoParameter::mode,c.mode,s);
    setModMonoParameter(ModMonoParameter::outputDb,c.outputDb,s);
}
namespace {
bool prepareModMonoImpl(float fs,const ModMonoControls& controls,ModMonoState& s,bool useMac) noexcept {
    const auto c=controls;s=ModMonoState{};s.controls=c;
    if(useMac){if(!prepareModTremoloCoreMac(fs,c.rate,c.intensity,s.tremolo))return false;}
    else prepareModTremoloCore(fs,c.rate,c.intensity,s.tremolo);
    if(!useMac)s.tremolo.voice.levelRise=s.tremolo.voice.levelFall=1.f/std::fmax(1.f,(1.f*.001f)*fs);
    prepareModChorus(fs,c.rate,c.intensity,c.outputDb,c.mode>=1.5f?1u:0u,s.chorus);
    s.outputTiming.sampleRate=s.polarityTiming.sampleRate=s.modelFadeTiming.sampleRate=s.bypassFadeTiming.sampleRate=fs;
    if(useMac) {
        s.outputTiming={fs,20.f};s.polarityTiming={fs,100.f};
        s.modelFadeTiming={fs,50.f};s.bypassFadeTiming={fs,50.f};
        s.output={0.f,0.f,0.f};s.polarity={0.f,0.f,0.f};
        if(!setModDecibels(s.output,s.outputTiming,c.outputDb,true)
           ||!setModPolarity(s.polarity,s.polarityTiming,0.f,true))return false;
        resetGainToTarget(s.output);resetGainToTarget(s.polarity);
    } else {
        setGainTarget(s.output,s.outputTiming,amps::pow10ForAudio(c.outputDb*.05f));resetGainToTarget(s.output);
    }
    s.currentModel=s.requestedModel=std::round(c.mode)>0.f?1u:0u;
    for(unsigned i=0;i<2;++i)s.modelFade[i]={i==s.currentModel?1.f:0.f,i==s.currentModel?1.f:0.f,0.f};
    s.currentBypass=s.requestedBypass=std::round(c.bypass)>0.f?1u:0u;
    s.processedFade={s.currentBypass?0.f:1.f,s.currentBypass?0.f:1.f,0.f};
    s.bypassFade={s.currentBypass?1.f:0.f,s.currentBypass?1.f:0.f,0.f};
    const std::array<float,7> pub{{c.bypass,c.rate,0.f,6.f,c.intensity,c.mode,c.outputDb}};
    const std::array<unsigned,7> modes{{2,0,1,1,0,1,0}};
    for(unsigned i=0;i<7;++i)init(s.publicParameters[i],pub[i],modes[i]);
    const float stepMilliseconds=useMac?1000.f:1.f;
    const std::array<float,12> trem{{useMac?s.tremolo.frequency:modRateHertz(c.rate),0.f,13.f,c.intensity,0.f,0.f,0.f,0.f,1.f,stepMilliseconds,stepMilliseconds,0.f}};
    for(unsigned i=0;i<12;++i)init(s.tremoloParameters[i],trem[i],i==1||i==2||i==4?1u:i==8?2u:0u);
    init(s.gainParameters[0],c.outputDb);init(s.gainParameters[1],0.f,2);
    const std::array<float,9> chorus{{c.rate,0.f,13.f,c.intensity,0.f,c.mode>=1.5f?1.f:0.f,c.outputDb-3.f,c.outputDb-5.f,c.outputDb-6.f}};
    for(unsigned i=0;i<9;++i)init(s.chorusParameters[i],chorus[i],i==1||i==2||i==4||i==5?1u:0u);
    return true;
}
}
void prepareModMono(float fs,const ModMonoControls& controls,ModMonoState& s) noexcept {
    (void)prepareModMonoImpl(fs,controls,s,false);
}
bool prepareModMonoMac(float fs,const ModMonoControls& controls,ModMonoState& s) noexcept {
    const auto c=controls;
    if(fs!=48000.f||!std::isfinite(c.rate)||c.rate<0.f||c.rate>1.f
       ||!std::isfinite(c.intensity)||c.intensity<0.f||c.intensity>1.f
       ||(c.mode!=0.f&&c.mode!=1.f&&c.mode!=2.f)
       ||!std::isfinite(c.outputDb)||c.outputDb<-24.f||c.outputDb>24.f
       ||(c.bypass!=0.f&&c.bypass!=1.f))return false;
    ModMonoState next;
    if(!prepareModMonoImpl(fs,c,next,true))return false;
    std::memcpy(&s,&next,sizeof(s));return true;
}
namespace {
bool advanceModMonoParametersImpl(ModMonoState& s,mac::MacModChorusRuntimeState* macState,
    float* levelValue=nullptr,mac::MacModTremoloClockRuntime* tremoloClock=nullptr,
    const ModSourceClock* source=nullptr,mac::MacModTremoloMorphRuntime* morph=nullptr) noexcept {
    float value;
    for(unsigned i=0;i<7;++i)if(amps::advanceAmpParameterBlock(s.publicParameters[i],value))
        if(!deliverPublic(i,value,s,macState!=nullptr))return false;
    for(unsigned i=0;i<12;++i)if(amps::advanceAmpParameterBlock(s.tremoloParameters[i],value)){
        if(i==0){
            if(macState){
                if(tremoloClock){if(!mac::setMacModTremoloClockHertz(value,s.tremolo,*tremoloClock))return false;}
                else if(!setModTremoloFrequencyMac(value,s.tremolo))return false;
            }
            else{s.tremolo.frequency=value;s.tremolo.voice.increment=value/s.tremolo.depthTiming.sampleRate;}
        }
        if(i==3){
            if(macState){if(!setModTremoloIntensityMac(value,s.tremolo))return false;}
            else setModTremoloIntensity(value,s.tremolo);
        }
        if(macState){
            if(morph&&i>=4&&i<=7){
#if defined(__APPLE__) && defined(__aarch64__)
                if(!mac::setMacModTremoloMorphParameter(i,value,s.tremolo,*morph))return false;
#else
                return false;
#endif
            }
            if(i==1&&(!tremoloClock||!mac::setMacModTremoloClockSync(value,s.tremolo,*tremoloClock,source)))return false;
            if(i==2&&(!tremoloClock||!mac::setMacModTremoloClockNote(value,s.tremolo,*tremoloClock)))return false;
            if(i==8&&!setModTremoloVoiceGateMac(value,s.tremolo))return false;
            if(i==9&&!setModTremoloVoiceRiseMac(value,s.tremolo))return false;
            if(i==10&&!setModTremoloVoiceFallMac(value,s.tremolo))return false;
            if(i==11&&!setModTremoloLevelOffsetMac(value,s.tremolo,levelValue))return false;
        }
    }
    for(unsigned i=0;i<2;++i)if(amps::advanceAmpParameterBlock(s.gainParameters[i],value)){
        if(i==0){if(!setModDecibels(s.output,s.outputTiming,value,macState!=nullptr))return false;}
        else if(!setModPolarity(s.polarity,s.polarityTiming,value,macState!=nullptr))return false;
    }
    for(unsigned i=0;i<9;++i)if(amps::advanceAmpParameterBlock(s.chorusParameters[i],value)){
        if(macState) {
            if(i==1){
                if(!tremoloClock||!mac::setMacModPreparedClockSynced(macState->voice.clock,macState->voice.timeline,
                    value,source,mac::MacModSyncPhaseOrder::chorus))return false;
                continue;
            }
            if(i==2){
                if(!tremoloClock||!mac::setMacModClockChorusNoteIndex(macState->voice.clock,value))return false;
                continue;
            }
            if((i==0||i==3||i>=4)&&!mac::setMacModChorusScalarParameter(*macState,i,value))return false;
            continue;
        }
        if(i==0)s.chorus.nativeRate=value;
        if(i==3)s.chorus.intensity=value;
        if(i==5)setModChorusMixMode(unsigned(std::round(value)),s.chorus);
        if(i>=6)setModChorusLevel(i,value,s.chorus);
    }
    return true;
}
bool processModModelBlock32Impl(float* samples,ModMonoState& s,
    ModClockState* clock,const ModSourceClock* source,
    mac::MacModChorusRuntimeState* macState=nullptr,
    mac::MacModTremoloClockRuntime* tremoloClock=nullptr,
    mac::MacModTremoloMorphRuntime* morph=nullptr) noexcept {
    std::array<std::array<float,32>,2> paths;
    for(auto& p:paths)std::memcpy(p.data(),samples,128);
    processRingDelayBlock32(paths[s.alignmentPath].data(),s.modelAlignment);
    if(s.currentModel==0){
        if(macState){
            if(morph){
#if defined(__APPLE__) && defined(__aarch64__)
                if(!tremoloClock||!mac::processMacModTremoloMorphClockedBlock32(paths[0].data(),s.tremolo,*tremoloClock,*morph,source))return false;
#else
                return false;
#endif
            }else if(tremoloClock){
                if(!mac::processMacModTremoloClockedBlock32(paths[0].data(),s.tremolo,*tremoloClock,source))return false;
            }else if(!processModTremoloCoreMacWaveBlock32(paths[0].data(),s.tremolo))return false;
        }
        else processModTremoloCoreBlock32(paths[0].data(),s.tremolo);
        if(!processModGain32(paths[0].data(),s.output,macState!=nullptr,false)
           ||!processModGain32(paths[0].data(),s.polarity,macState!=nullptr,false))return false;
    }
    if(s.currentModel==1){
        if(macState) {
            if(!mac::processMacModChorusRuntimeBlock32(paths[1].data(),*macState,source))return false;
        }
        else if(clock)processModChorusClockedBlock32(paths[1].data(),s.chorus,*clock,source);
        else processModChorusBlock32(paths[1].data(),s.chorus);
    }
    for(unsigned i=0;i<2;++i)
        if(!processModGain32(paths[i].data(),s.modelFade[i],macState!=nullptr,true))return false;
    if(macState) {
        std::array<float,32> mixed;
        for(unsigned i=0;i<32;++i)mixed[i]=paths[0][i]+paths[1][i];
        if(!finiteBlock(mixed.data()))return false;
        std::memcpy(samples,mixed.data(),sizeof(mixed));
    } else for(unsigned i=0;i<32;++i)samples[i]=paths[0][i]+paths[1][i];
    if(s.currentModel==0&&s.requestedModel==1&&finished(s.modelFade[0])){
        s.currentModel=1;s.modelPending=0;if(!setModTarget(s.modelFade[1],s.modelFadeTiming,1.f,macState!=nullptr))return false;
    }
    if(s.currentModel==1&&s.requestedModel==0&&finished(s.modelFade[1])){
        s.currentModel=0;s.modelPending=0;if(!setModTarget(s.modelFade[0],s.modelFadeTiming,1.f,macState!=nullptr))return false;
    }
    return true;
}
bool processModMonoAudioBlock32Impl(float* samples,ModMonoState& s,
    ModClockState* clock,const ModSourceClock* source,
    mac::MacModChorusRuntimeState* macState=nullptr,
    mac::MacModTremoloClockRuntime* tremoloClock=nullptr,
    mac::MacModTremoloMorphRuntime* morph=nullptr) noexcept {
    std::array<float,32> dry;std::memcpy(dry.data(),samples,128);
    if(!processModModelBlock32Impl(samples,s,clock,source,macState,tremoloClock,morph))return false;
    processRingDelayBlock32(dry.data(),s.bypassAlignment);
    if(!processModGain32(dry.data(),s.bypassFade,macState!=nullptr,true)
       ||!processModGain32(samples,s.processedFade,macState!=nullptr,true))return false;
    if(macState) {
        std::array<float,32> mixed;
        for(unsigned i=0;i<32;++i)mixed[i]=dry[i]+samples[i];
        if(!finiteBlock(mixed.data()))return false;
        std::memcpy(samples,mixed.data(),sizeof(mixed));
    } else for(unsigned i=0;i<32;++i)samples[i]=dry[i]+samples[i];
    if(s.currentBypass){
        if(!s.requestedBypass&&finished(s.bypassFade)){
            s.currentBypass=0;s.bypassPending=0;if(!setModTarget(s.processedFade,s.bypassFadeTiming,1.f,macState!=nullptr))return false;
        }
        if(s.currentBypass)return true;
    }
    if(s.requestedBypass&&finished(s.processedFade)){
        s.currentBypass=s.requestedBypass;s.bypassPending=0;if(!setModTarget(s.bypassFade,s.bypassFadeTiming,1.f,macState!=nullptr))return false;
    }
    return true;
}
}
void advanceModMonoParameters(ModMonoState& s) noexcept {
    (void)advanceModMonoParametersImpl(s,nullptr);
}
void processModModelBlock32(float* samples,ModMonoState& s) noexcept {
    processModModelBlock32Impl(samples,s,nullptr,nullptr);
}
void processModMonoAudioBlock32(float* samples,ModMonoState& s) noexcept {
    processModMonoAudioBlock32Impl(samples,s,nullptr,nullptr);
}
void processModMonoBlock32(float* samples,ModMonoState& s) noexcept {
    advanceModMonoParameters(s);processModMonoAudioBlock32(samples,s);
}
void processModModelClockedBlock32(float* samples,ModMonoState& s,
                                 ModClockState& clock,const ModSourceClock* source) noexcept {
    processModModelBlock32Impl(samples,s,&clock,source);
}
void processModMonoAudioClockedBlock32(float* samples,ModMonoState& s,
                                     ModClockState& clock,const ModSourceClock* source) noexcept {
    processModMonoAudioBlock32Impl(samples,s,&clock,source);
}
void processModMonoClockedBlock32(float* samples,ModMonoState& s,
                                ModClockState& clock,const ModSourceClock* source) noexcept {
    advanceModMonoParameters(s);processModMonoAudioClockedBlock32(samples,s,clock,source);
}
bool processModMonoMacClockedBlock32(float* samples,ModMonoState& s,
    mac::MacModChorusRuntimeState& macState,const ModSourceClock* source) noexcept {
    float projectedValue=1.f;
    return processModMonoMacClockedBlock32(samples,s,macState,source,projectedValue);
}
namespace {
bool processMacMono(float* samples,ModMonoState& s,mac::MacModChorusRuntimeState& macState,
    const ModSourceClock* source,float& levelValue,mac::MacModTremoloClockRuntime* tremoloClock,
    mac::MacModTremoloMorphRuntime* morph=nullptr) noexcept {
    const auto& c=s.controls;
    if(!samples||!std::isfinite(c.rate)||c.rate<0.f||c.rate>1.f
       ||!std::isfinite(c.intensity)||c.intensity<0.f||c.intensity>1.f
       ||(c.mode!=0.f&&c.mode!=1.f&&c.mode!=2.f)
       ||!std::isfinite(c.outputDb)||c.outputDb<-24.f||c.outputDb>24.f
       ||(c.bypass!=0.f&&c.bypass!=1.f))return false;
    if(!finiteBlock(samples)||!macEntryGainsReady(s)||(morph&&(!tremoloClock||!morph->prepared)))return false;
    return advanceModMonoParametersImpl(s,&macState,&levelValue,tremoloClock,source,morph)
        &&processModMonoAudioBlock32Impl(samples,s,nullptr,source,&macState,tremoloClock,morph);
}
}
bool processModMonoMacClockedBlock32(float* samples,ModMonoState& s,
    mac::MacModChorusRuntimeState& macState,const ModSourceClock* source,float& levelValue) noexcept {
    return processMacMono(samples,s,macState,source,levelValue,nullptr);
}
bool processModMonoMacClockedBlock32(float* samples,ModMonoState& s,
    mac::MacModChorusRuntimeState& macState,const ModSourceClock* source,float& levelValue,
    mac::MacModTremoloClockRuntime& tremoloClock) noexcept {
    return processMacMono(samples,s,macState,source,levelValue,&tremoloClock);
}
bool processModMonoMacClockedBlock32(float* samples,ModMonoState& s,
    mac::MacModChorusRuntimeState& macState,const ModSourceClock* source,float& levelValue,
    mac::MacModTremoloClockRuntime& tremoloClock,mac::MacModTremoloMorphRuntime& morph) noexcept {
    return processMacMono(samples,s,macState,source,levelValue,&tremoloClock,&morph);
}
}
