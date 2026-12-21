#include "RecoveredMetronome.hpp"
#include "../RecoveredFilterMath.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
namespace reloaded::dsp::metronome {
namespace {
constexpr std::array<unsigned,21> beatCounts{{2,3,4,5,6,7,8,9,10,11,12,13,3,6,9,12,5,5,7,7,7}};
bool valid(const MetronomeControls& c)noexcept{
    if(!std::isfinite(c.volumeDecibels)||c.volumeDecibels< -12.f||c.volumeDecibels>12.f||!std::isfinite(c.pan)||c.pan< -1.f||c.pan>1.f||c.timeSignature>20||c.noteLength>3||c.soundSet>5)return false;
    for(auto v:c.steps)if(v>3)return false;return true;
}
int patternIndex(const MetronomeState& s,int tick)noexcept{const int n=int(s.patternLength),r=tick%n;return r<0?r+n:r;}
std::int64_t roundedDivide(std::int64_t n,std::int64_t d)noexcept{return(n+(n<0?-d/2:d/2))/d;}
void removeFrameEvent(MetronomeState& s,int event)noexcept{
    int previous=-1;for(int at=s.eventHead;at>=0;at=s.eventNext[unsigned(at)]){
        if(at==event){if(previous<0)s.eventHead=s.eventNext[unsigned(at)];else s.eventNext[unsigned(previous)]=s.eventNext[unsigned(at)];s.eventNext[unsigned(at)]=-1;return;}previous=at;}
}
void insertFrameEvent(MetronomeState& s,int event,std::int64_t frame)noexcept{
    removeFrameEvent(s,event);s.eventFrames[unsigned(event)]=frame;int previous=-1,at=s.eventHead;
    while(at>=0&&s.eventFrames[unsigned(at)]<=frame){previous=at;at=s.eventNext[unsigned(at)];}
    s.eventNext[unsigned(event)]=at;if(previous<0)s.eventHead=event;else s.eventNext[unsigned(previous)]=event;
}
void scheduleBridge(MetronomeState& s)noexcept{
    if(s.tickQueued)insertFrameEvent(s,1,metronomeTickFrame(s.clock,s.tickDue));else removeFrameEvent(s,1);
}
void scheduleBeat(MetronomeState& s)noexcept{
    // Source removes the previous tick event, notifying the bridge, before
    // inserting the new event. Keep event ordering for equal frame times.
    s.tickQueued=false;scheduleBridge(s);
    if(!s.playing)return;
    const auto idx=patternIndex(s,s.currentTick);
    const float raw=std::round((s.patterns[0][unsigned(idx)].offset*s.swing+float(s.currentTick))*48000.f);
    const auto ticks=roundedDivide(std::int64_t(raw)*std::int64_t(s.numerator*4),s.denominator)+s.seekOrigin;
    s.tickDue=std::max(ticks,metronomeClockTicks(s.clock));s.tickQueued=true;scheduleBridge(s);
}
void rescheduleFromNow(MetronomeState& s)noexcept{
    if(!s.playing){s.tickQueued=false;scheduleBridge(s);return;}
    const auto ticks=(metronomeClockTicks(s.clock)-s.seekOrigin)*std::int64_t(s.denominator);
    const auto rounded=roundedDivide(ticks,s.numerator*4);
    s.currentTick=std::int32_t(std::ceil(float(rounded)*2.0833333e-5f));s.lastTick=s.currentTick;scheduleBeat(s);
}
void setPlaying(MetronomeState& s,bool playing)noexcept{
    if(s.playing!=unsigned(playing)){s.playing=unsigned(playing);insertFrameEvent(s,0,metronomeClockFrame(s.clock));}
    else if(!s.playingDirty)return;
    s.playingDirty=0;rescheduleFromNow(s);
}
void setTempo(MetronomeState& s,double bpm)noexcept{
    const bool changed=setMetronomeClockBpm(s.clock,bpm);if(!changed&&!s.rhythmDirty)return;
    if(changed)scheduleBridge(s);s.rhythmDirty=0;scheduleBeat(s);
}
void seek(MetronomeState& s,std::int64_t quarterTicks)noexcept{
    const auto origin=metronomeClockTicks(s.clock)-quarterTicks;if(s.seekOrigin==origin)return;
    s.seekOrigin=origin;insertFrameEvent(s,0,metronomeClockFrame(s.clock));rescheduleFromNow(s);
}
void rebuildPattern(MetronomeState& s)noexcept{
    for(auto& voice:s.patterns)for(auto& cell:voice)cell.muted=1;
    for(unsigned beat=0;beat<13;++beat){const unsigned base=beat*(s.controls.noteLength+1);const unsigned state=s.controls.steps[beat];
        if(state==1)continue;
        s.patterns[state==2?0u:state==3?2u:1u][base].muted=0;
        for(unsigned sub=1;sub<=s.controls.noteLength;++sub)s.patterns[1][base+sub].muted=0;
    }
}
void updateRhythm(MetronomeState& s)noexcept{
    s.numerator=1;s.denominator=int((s.controls.noteLength+1)*4);rescheduleFromNow(s);
    s.patternLength=s.beats*(s.controls.noteLength+1);rebuildPattern(s);
}
void selectSound(MetronomeState& s)noexcept{
    for(unsigned i=0;i<3;++i){auto& voice=s.voices[i];const auto sample=metronomeSample(s.controls.soundSet,i);
        voice.floatSamples=nullptr;voice.int16Samples=sample.samples;voice.frames=sample.frames;voice.fileSampleRate=48000.f;
        voice.end=std::int64_t(voice.frames)<<32;voice.position=voice.end;
        voice.increment=std::int64_t(std::round(double(((voice.sampleRate*4294967296.f)*voice.pitch)*2.0833333e-5f)));
    }
}
void fireBeat(MetronomeState& s)noexcept{
    const unsigned idx=unsigned(patternIndex(s,s.currentTick));
    if(s.controls.active)for(unsigned v=0;v<3;++v)if(!s.patterns[v][idx].muted){auto& voice=s.voices[v];
        const float angle=((voice.pan+1.f)*.5f)*1.5707964f;voice.position=0;
        voice.left=crtFilterCos(angle)*voice.volume;voice.right=crtFilterSin(angle)*voice.volume;}
    s.lastTick=s.currentTick;++s.currentTick;scheduleBeat(s);
}
}
bool prepareMetronome48k(MetronomeState& s,const MetronomeControls& controls)noexcept{
    if(!valid(controls))return false;const auto selected=controls;s=MetronomeState{};s.controls=selected;s.beats=beatCounts[selected.timeSignature];
    const float volume=amps::pow10ForAudio(selected.volumeDecibels*.05f);
    for(auto& v:s.voices){v.volume=volume;v.pan=selected.pan;}
    s.numerator=1;s.denominator=int((selected.noteLength+1)*4);s.patternLength=s.beats*(selected.noteLength+1);
    rebuildPattern(s);selectSound(s);return true;
}
bool setMetronomeControls(MetronomeState& s,const MetronomeControls& c)noexcept{
    if(!valid(c))return false;const auto old=s.controls;s.controls=c;
    if(old.timeSignature!=c.timeSignature){s.beats=beatCounts[c.timeSignature];updateRhythm(s);}
    if(old.noteLength!=c.noteLength)updateRhythm(s);
    if(old.soundSet!=c.soundSet)selectSound(s);
    if(old.volumeDecibels!=c.volumeDecibels){const float gain=amps::pow10ForAudio(c.volumeDecibels*.05f);for(auto& v:s.voices)v.volume=gain;}
    if(old.pan!=c.pan)for(auto& v:s.voices)v.pan=c.pan;
    if(old.steps!=c.steps)rebuildPattern(s);return true;
}
void processMetronomeVoice(float* left,float* right,unsigned offset,unsigned frames,MetronomeVoiceState& s)noexcept{
    if(std::int32_t(std::uint64_t(s.position)>>32)>=std::int32_t(s.frames)||(!s.floatSamples&&!s.int16Samples))return;
    for(unsigned i=offset;i<offset+frames;++i){const auto index=std::uint32_t(std::uint64_t(s.position)>>32);float current=0.f,next=0.f;
        if(s.floatSamples){if(index<s.frames)current=s.floatSamples[index];if(index+1<s.frames)next=s.floatSamples[index+1];}
        else{if(index<s.frames)current=float(s.int16Samples[index]);if(index+1<s.frames)next=float(s.int16Samples[index+1]);}
        const float fraction=float(std::uint32_t(s.position))*2.3283064e-10f;
        float sample=(next-current)*fraction+current;
        if(!s.floatSamples)sample=sample*3.0517578e-5f;
        left[i]=sample*s.left+left[i];right[i]=sample*s.right+right[i];s.position=std::min(s.position+s.increment,s.end);
    }
}
bool processMetronomeBlock32(float* left,float* right,MetronomeState& s,const MetronomeSourceClock& clock)noexcept{
    if(!std::isfinite(clock.bpm)||clock.bpm<40.||clock.bpm>240.)return false;
    setPlaying(s,clock.playing!=0);setTempo(s,clock.bpm);if(clock.resync&&clock.playing)s.seekDirty=1;
    if(s.seekDirty){s.seekDirty=0;seek(s,clock.quarterTicks);}
    unsigned offset=0;
    while(offset<32){const auto now=metronomeClockFrame(s.clock);unsigned count=32-offset;
        if(s.eventHead>=0){if(s.eventFrames[unsigned(s.eventHead)]<=now){const int event=s.eventHead;removeFrameEvent(s,event);
                if(event==1){if(s.tickQueued){s.tickQueued=false;scheduleBridge(s);fireBeat(s);}scheduleBridge(s);}}
            if(s.eventHead>=0){const auto distance=s.eventFrames[unsigned(s.eventHead)]-now;count=unsigned(std::max<std::int64_t>(0,std::min<std::int64_t>(count,distance)));}}
        if(count){advanceMetronomeClockFrames(s.clock,count);for(auto& v:s.voices)processMetronomeVoice(left,right,offset,count,v);offset+=count;}
    }return true;
}
int metronomeCurrentStep(const MetronomeState& s)noexcept{return patternIndex(s,s.lastTick)/int(s.controls.noteLength+1);}
}
