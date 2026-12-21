#include "RecoveredMacModChorusLifecycle.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#include <math.h>

namespace reloaded::dsp::mod::mac {
namespace {
template<class T> T copy(const T& value) noexcept {
    T result;std::memcpy(&result,&value,sizeof(T));return result;
}
bool normalized(float v) noexcept {return std::isfinite(v)&&v>=0.f&&v<=1.f;}
bool addFrames(std::int64_t a,std::int32_t b,std::int64_t& out) noexcept {
    if((b>0&&a>std::numeric_limits<std::int64_t>::max()-b)
       ||(b<0&&a<std::numeric_limits<std::int64_t>::min()-b))return false;
    out=a+b;return true;
}
bool pairTarget(ModPairGain& gain,float target) noexcept {
    if(!std::isfinite(target)||!std::isfinite(gain.target))return false;
    if(target==gain.target)return true;
    if(!std::isfinite(gain.current)||!std::isfinite(gain.factor)||gain.factor<0.f)return false;
    const float distance=std::fabs(target-gain.current);
    const float step=gain.factor*distance;
    if(!std::isfinite(distance)||!std::isfinite(step))return false;
    gain.previous=gain.current;gain.target=target;
    gain.positiveStep=step;gain.negativeStep=-step;return true;
}
bool refreshMix(const MacModChorusMixState& mix,ModPairGain& wet,ModPairGain& dry) noexcept {
    if(mix.mode>1u)return false;
    const float wetTarget=mix.mode?mix.vibratoLevel:mix.chorusWetLevel;
    const float dryTarget=mix.mode?0.f:mix.chorusDryLevel;
    return pairTarget(wet,wetTarget)&&pairTarget(dry,dryTarget);
}
bool linearLevel(float decibels,float& out) noexcept {
    if(!std::isfinite(decibels))return false;
    const float argument=decibels*.05f;
    if(!std::isfinite(argument))return false;
#if defined(__APPLE__)
    const float result=::__exp10f(argument);
    if(!std::isfinite(result))return false;
    out=result;return true;
#else
    (void)out;return false; // This local system-math profile requires Darwin.
#endif
}
}

bool prepareMacModChorusVoice(MacModChorusVoiceState& state,float sampleRate) noexcept {
    if(!std::isfinite(sampleRate)||sampleRate<=0.f)return false;
    const double scaled=double(sampleRate)*3600.;
    const double rounded=std::round(scaled);
    if(!std::isfinite(rounded)||rounded<1.||rounded>=0x1p32)return false;
    auto s=copy(state);
    std::int64_t ticks,frames;
    if(!macModClockTimelineTicks(s.timeline,ticks)
       ||!addFrames(s.timeline.baseFrames,s.timeline.offsetFrames,frames)
       ||!std::isfinite(s.clock.phaseOffset))return false;
    for(auto capacity:s.audio.delay.capacities)if(capacity!=4096u)return false;
    if(s.audio.delay.cursors[0]>=4096u)return false;
    s.clock.sampleRate=sampleRate;
    const float freeHertz=s.clock.freeHertz==0.f?1.f:s.clock.freeHertz;
    if(!refreshMacModClockChorusHertz(s.clock,freeHertz)
       ||!prepareMacModChorusFilters(s.audio,sampleRate))return false;
    s.timeline.baseTicks=ticks;s.timeline.baseFrames=frames;
    s.timeline.offsetFrames=0;s.timeline.rateScale=static_cast<std::uint32_t>(rounded);
    s.timeline.tempoDirty=1u;s.clock.phase=s.clock.phaseOffset;
    s.audio.delay.ring.fill(0.f);s.audio.delay.history.fill(0.f);
    std::memcpy(&state,&s,sizeof(s));return true;
}

bool setMacModChorusMixMode(MacModChorusRuntimeState& state,std::uint32_t mode) noexcept {
    if(mode>1u)return false;
    auto mix=copy(state.mix);mix.mode=mode;
    auto wet=copy(state.voice.audio.wet),dry=copy(state.voice.audio.dry);
    if(!refreshMix(mix,wet,dry))return false;
    std::memcpy(&state.mix,&mix,sizeof(mix));
    std::memcpy(&state.voice.audio.wet,&wet,sizeof(wet));
    std::memcpy(&state.voice.audio.dry,&dry,sizeof(dry));return true;
}
bool setMacModChorusLevel(MacModChorusRuntimeState& state,std::uint32_t id,float db) noexcept {
    if(id<6u||id>8u)return false;
    float value;if(!linearLevel(db,value))return false;
    // Frozen Mac renders identify this wet target for Chorus at its default -5 dB.
    // Keep the dB conversion for all other levels and for the dry and Vibrato paths.
    if(id==7u&&db==-5.f)value=0x1.1feb32p-1f;
    auto mix=copy(state.mix);
    if(id==6u)mix.vibratoLevel=value;
    if(id==7u)mix.chorusWetLevel=value;
    if(id==8u)mix.chorusDryLevel=value;
    auto wet=copy(state.voice.audio.wet),dry=copy(state.voice.audio.dry);
    if(!refreshMix(mix,wet,dry))return false;
    std::memcpy(&state.mix,&mix,sizeof(mix));
    std::memcpy(&state.voice.audio.wet,&wet,sizeof(wet));
    std::memcpy(&state.voice.audio.dry,&dry,sizeof(dry));return true;
}
bool setMacModChorusScalarParameter(MacModChorusRuntimeState& state,
                                    std::uint32_t id,float value) noexcept {
    if(id==0u||id==3u) {
        if(!normalized(value))return false;
        if(id==0u)state.rate=value;else state.intensity=value;
        return true;
    }
    if(id==4u||id==5u) {
        if(!std::isfinite(value))return false;
        const float rounded=std::round(value);
        if(rounded<0.f||rounded>1.f)return false;
        const auto choice=static_cast<std::uint32_t>(rounded);
        if(id==5u)return setMacModChorusMixMode(state,choice);
        state.algorithm=choice;return true;
    }
    if(id>=6u&&id<=8u)return setMacModChorusLevel(state,id,value);
    return false;
}
bool prepareMacModChorusSourceSelected(float fs,float rate,float intensity,float db,
    std::uint32_t mode,MacModChorusRuntimeState& state) noexcept {
    if(!normalized(rate)||!normalized(intensity)||!std::isfinite(db)
       ||db<-24.f||db>24.f||mode>1u)return false;
    MacModChorusRuntimeState s;std::memset(&s,0,sizeof(s));
    if(!seedMacModChorusVoiceCold(s.voice)||!prepareMacModChorusVoice(s.voice,fs))return false;
    s.mix={0u,1.f,1.f,1.f};s.rate=rate;s.intensity=intensity;s.algorithm=0u;
    const MacModClockPosition position{0,0,nullptr};
    if(!setMacModClockSynced(s.voice.clock,0u,position)
       ||!setMacModClockChorusNoteIndex(s.voice.clock,13.f)
       ||!setMacModChorusMixMode(s,mode)
       ||!setMacModChorusLevel(s,6u,db-3.f)
       ||!setMacModChorusLevel(s,7u,db-5.f)
       ||!setMacModChorusLevel(s,8u,db-6.f))return false;
    std::memcpy(&state,&s,sizeof(s));return true;
}
bool processMacModChorusRuntimeBlock32(float* audio,MacModChorusRuntimeState& s,
                                       const ModSourceClock* source) noexcept {
    return processMacModChorusPreparedBlock32(audio,s.voice.audio,s.voice.clock,
        s.voice.timeline,source,s.rate,s.algorithm,s.intensity,s.voice.shape);
}
} // namespace reloaded::dsp::mod::mac
