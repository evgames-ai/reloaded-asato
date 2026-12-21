#include "RecoveredMacModTremoloMorph.hpp"
#include "RecoveredMacModSlew.hpp"
#include "RecoveredMacModSlewPreparation.hpp"
#include "RecoveredMacModTremoloMath.hpp"
#include <cmath>
#include <cstring>

#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
namespace reloaded::dsp::mod::mac {
namespace {
float bits(std::uint32_t word) noexcept {float value;std::memcpy(&value,&word,4);return value;}
float systemExp2(float value,void*) noexcept {
    float(*volatile function)(float)=&::exp2f;return function(value);
}
float systemPower(float base,float exponent,void*) noexcept {
    float(*volatile function)(float,float)=&::powf;return function(base,exponent);
}
float scale(const ModSlewState& state) noexcept {
    return static_cast<std::uint8_t>(state.useTimeScale)?state.timeScale:1.f;
}
bool configurationReady(const ModSlewState& state) noexcept {
    return std::isfinite(state.release)&&std::isfinite(state.downTime)
        &&(!static_cast<std::uint8_t>(state.useTimeScale)||std::isfinite(state.timeScale));
}
bool prepareEnvelope(float fs,float attackDen,ModSlewState& state,bool reciprocal,
    MacModTremoloMorphProviders providers) noexcept {
    const float selectedScale=scale(state);
    const float releaseDen=(state.release+bits(0x37be37c6u))*fs;
    const float downBase=1.f-bits(0x38e90453u)/(state.downTime+bits(0x38e90453u));
    state.sampleRate=fs;state.mode=4;state.attack=state.upTime=bits(0x3dcccccdu);
    state.attackStep=selectedScale/attackDen;state.releaseStep=selectedScale/releaseDen;
    const float numerator=selectedScale*44100.f;
    const float inverse=reciprocal?1.f/fs:0.f;
    const float exponent=reciprocal?numerator*inverse:numerator/fs;
    const float expArgument=exponent*bits(0xbad1feb0u);
    const float expReturn=providers.exp2(expArgument,providers.context);
    if(!std::isfinite(expReturn))return false;
    state.upCurve=1.f-expReturn;
    const float powerReturn=providers.power(downBase,exponent,providers.context);
    if(!std::isfinite(powerReturn))return false;
    state.downCurve=1.f-powerReturn;
    const float minimumNumerator=selectedScale*.01f;
    state.minimumStep=reciprocal?minimumNumerator*inverse:minimumNumerator/fs;
    return std::isfinite(state.attackStep)&&std::isfinite(state.releaseStep)
        &&std::isfinite(state.upCurve)&&std::isfinite(state.downCurve)&&std::isfinite(state.minimumStep);
}
void startMorph(const ModPrimaryVoiceState& voice,MacModTremoloWaveBank& bank) noexcept {
    if(bank.morph.current==0.f){
        std::memcpy(&bank.previous.target,&voice.output,4);
        std::memcpy(&bank.previous.intermediate,&voice.output,4);
        std::memcpy(&bank.previous.current,&voice.output,4);
    }
    bank.morph.target=1.f;bank.dirty=1;
}
void queueShape(std::uint32_t shape,const ModPrimaryVoiceState& voice,MacModTremoloWaveBank& bank) noexcept {
    if(shape==bank.pendingShapeA)return;
    bank.pendingShapeA=shape;startMorph(voice,bank);
}
void queueSlew(std::uint32_t mode,const ModPrimaryVoiceState& voice,MacModTremoloWaveBank& bank) noexcept {
    if(mode==bank.pendingSlewMode)return;
    bank.pendingSlewMode=mode;startMorph(voice,bank);
}
bool retimeSlew(float sum,float quarter,ModSlewState& state,
    MacModWaveModePower32 power,void* context) noexcept {
    const float selectedScale=scale(state),fs=state.sampleRate;
    const float attackAdjusted=::fmaf(sum,.25f,bits(0x37be37c6u));
    const float attackDen=attackAdjusted*fs;
    state.attackStep=selectedScale/attackDen;
    const float releaseDen=(state.release+bits(0x37be37c6u))*fs;
    state.releaseStep=selectedScale/releaseDen;
    const float curve=bits(0x38e90453u);
    const float upBase=1.f-curve/(quarter+curve);
    const float downBase=1.f-curve/(state.downTime+curve);
    const float exponent=(selectedScale*44100.f)/fs;
    const float upReturn=power(upBase,exponent,context);
    if(!std::isfinite(upReturn))return false;
    state.upCurve=1.f-upReturn;
    const float downReturn=power(downBase,exponent,context);
    if(!std::isfinite(downReturn))return false;
    state.downCurve=1.f-downReturn;state.minimumStep=(selectedScale*.01f)/fs;
    return std::isfinite(state.attackStep)&&std::isfinite(state.releaseStep)
        &&std::isfinite(state.upCurve)&&std::isfinite(state.downCurve)&&std::isfinite(state.minimumStep);
}
bool retime(ModTremoloCoreState& core,MacModTremoloMorphRuntime& runtime,
    MacModWaveModePower32 power,void* context) noexcept {
    const float sum=runtime.shapeBias+runtime.rawSmoothing;
    if(!std::isfinite(sum))return false;
    runtime.smoothing=sum;
    const auto mode=sum==0.f?0u:4u;
    queueSlew(mode,core.voice,runtime.primary);
    queueSlew(mode,runtime.siblingVoice,runtime.sibling);
    if(sum==0.f)return true;
    auto& a=core.voice.slew;auto& b=runtime.siblingVoice.slew;
    if(!power||!std::isfinite(a.sampleRate)||a.sampleRate<=0.f
       ||!std::isfinite(b.sampleRate)||b.sampleRate<=0.f
       ||!configurationReady(a)||!configurationReady(b))return false;
    const float quarter=sum*.25f;
    a.attack=b.attack=a.upTime=quarter;
    if(!retimeSlew(sum,quarter,a,power,context))return false;
    b.upTime=quarter;return retimeSlew(sum,quarter,b,power,context);
}
bool finiteGain(const GainState& gain) noexcept {
    return std::isfinite(gain.current)&&std::isfinite(gain.target)&&std::isfinite(gain.remainingSamples);
}
}
bool prepareMacModMorphEnvelopesWithProviders(float fs,ModSlewState& morph,ModSlewState& previous,
    MacModTremoloMorphProviders providers) noexcept {
    if(!std::isfinite(fs)||fs<=0.f||!providers.exp2||!providers.power
       ||!configurationReady(morph)||!configurationReady(previous))return false;
    const float attackDen=fs*bits(0x3dccd8b0u);
    return prepareEnvelope(fs,attackDen,morph,false,providers)
        &&prepareEnvelope(fs,attackDen,previous,true,providers);
}
bool prepareMacModMorphEnvelopes(float fs,ModSlewState& morph,ModSlewState& previous) noexcept {
    return prepareMacModMorphEnvelopesWithProviders(fs,morph,previous,{systemExp2,systemPower,nullptr});
}
bool prepareMacModTremoloMorph48k(const ModTremoloCoreState& core,MacModTremoloMorphRuntime& runtime) noexcept {
    if(core.depthTiming.sampleRate!=48000.f||core.voice.slew.sampleRate!=48000.f
       ||!std::isfinite(core.voice.phase)||!std::isfinite(core.voice.increment))return false;
    MacModTremoloMorphRuntime next;
    next.siblingVoice=core.voice;
    if(!prepareMacModSlewCoefficients(48000.f,next.siblingVoice.slew)
       ||!prepareMacModMorphEnvelopes(48000.f,next.primary.morph,next.primary.previous)
       ||!prepareMacModMorphEnvelopes(48000.f,next.sibling.morph,next.sibling.previous))return false;
    next.prepared=true;runtime=next;return true;
}
bool setMacModTremoloMorphParameterWithPower(unsigned slot,float value,ModTremoloCoreState& core,
    MacModTremoloMorphRuntime& runtime,MacModWaveModePower32 power,void* context) noexcept {
    if(slot<4||slot>7||!std::isfinite(value))return false;
    if(slot==4){
        constexpr std::uint32_t shapes[]{3,6,4,5};
        std::uint32_t shape=0;float bias=0.f;
        if(value>=1.f&&value<5.f){
            const auto index=static_cast<std::uint32_t>(value)-1u;
            shape=shapes[index];if(index!=0)bias=bits(0x3ccccccdu);
        }
        queueShape(shape,core.voice,runtime.primary);
        queueShape(shape,runtime.siblingVoice,runtime.sibling);
        runtime.shapeBias=bias;return retime(core,runtime,power,context);
    }
    if(slot==5){
        runtime.primary.rawWaveControl=value;
        const float split=::fmaf(value,.5f,.5f);
        if(!std::isfinite(split))return false;
        core.voice.wave.split=split;
        runtime.sibling.rawWaveControl=value;runtime.siblingVoice.wave.split=split;return true;
    }
    if(slot==6){runtime.halfControl6=value*.5f;return true;}
    runtime.rawSmoothing=value;return retime(core,runtime,power,context);
}
bool setMacModTremoloMorphParameter(unsigned slot,float value,ModTremoloCoreState& core,
    MacModTremoloMorphRuntime& runtime) noexcept {
    return setMacModTremoloMorphParameterWithPower(slot,value,core,runtime,systemPower,nullptr);
}
bool advanceMacModPrimaryVoiceWithMorph(ModPrimaryVoiceState& voice,MacModTremoloWaveBank& bank) noexcept {
    if(!std::isfinite(voice.phase)||!std::isfinite(voice.increment)||!std::isfinite(voice.phaseOffset)
       ||!std::isfinite(voice.level)||!std::isfinite(voice.levelTarget)
       ||!std::isfinite(voice.levelRise)||!std::isfinite(voice.levelFall))return false;
    const float next=voice.increment+voice.phase;
    if(!std::isfinite(next))return false;
    voice.phase=next-std::floor(next);voice.reportedPhase=voice.phase;
    const float shifted=voice.phase+voice.phaseOffset;
    if(!std::isfinite(shifted))return false;
    voice.shiftedPhase=shifted-std::floor(shifted);
    if(voice.level<voice.levelTarget){
        voice.level=voice.levelRise+voice.level;
        if(voice.level>voice.levelTarget)voice.level=voice.levelTarget;
    }else if(voice.level>voice.levelTarget){
        voice.level=voice.level-voice.levelFall;
        if(voice.level<voice.levelTarget)voice.level=voice.levelTarget;
    }
    float wave;
    if(!sampleMacModWaveMode(voice.shiftedPhase,voice.wave,bank.first,wave))return false;
    const float oldFiltered=voice.slew.current;voice.slew.target=wave;
    if(!advanceMacModSlew(voice.slew))return false;
    float result=oldFiltered;
    if(bank.dirty){
        bank.previous.target=oldFiltered;
        const float delta=bank.previous.current-oldFiltered;
        result=::fmaf(delta,bank.morph.current,oldFiltered);
        if(!std::isfinite(result)||!advanceMacModSlew(bank.morph)||!advanceMacModSlew(bank.previous))return false;
        if(bank.morph.target==1.f){
            if(bank.morph.current==1.f){
                bank.first.mode=bank.pendingShapeA;bank.second.mode=bank.pendingShapeB;
                voice.wave.invert=(voice.wave.invert&0xffffff00u)|bank.pendingInvertA;
                bank.secondWave.invert=(bank.secondWave.invert&0xffffff00u)|bank.pendingInvertB;
                voice.slew.mode=bank.pendingSlewMode;bank.morph.target=0.f;
            }
        }else if(bank.morph.current==0.f)bank.dirty=0;
    }
    if(!std::isfinite(result))return false;
    voice.output=result;return true;
}
bool processMacModTremoloMorphClockedBlock32(float* samples,ModTremoloCoreState& core,
    MacModTremoloClockRuntime& clock,MacModTremoloMorphRuntime& runtime,const ModSourceClock* source) noexcept {
    if(!samples||!runtime.prepared||!finiteGain(core.depth)||!finiteGain(core.level)
       ||!beginMacModTremoloClockBlock(core,clock,source))return false;
    bool result=true;
    for(unsigned i=0;i<32;++i){
        const float depth=advanceModScalarGain(core.depth),level=advanceModScalarGain(core.level);
        const auto frame=evaluateMacTremoloVca(samples[i],depth,core.voice.output,core.voice.level,core.voice.baseline,level);
        if(!std::isfinite(frame.output)||!finiteGain(core.depth)||!finiteGain(core.level)){result=false;break;}
        samples[i]=frame.output;
        if(!advanceMacModPrimaryVoiceWithMorph(core.voice,runtime.primary)){result=false;break;}
    }
    std::memcpy(&clock.clock.phase,&core.voice.phase,4);std::memcpy(&clock.clock.increment,&core.voice.increment,4);
    return result;
}
}
