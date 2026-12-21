#include "RecoveredModClock.hpp"
#include <cmath>

namespace reloaded::dsp::mod {
void refreshModClockFrequency(ModClockState& s) noexcept {
    // Preserve the original double operation order before its float narrowing.
    const double duration=((double(s.periodTicks)*2.0833333333333333e-5)*60.)/s.timer.bpm;
    s.syncHertz=float(1./duration);
    s.increment=(s.synced?s.syncHertz:s.freeHertz)/s.sampleRate;
}
void setModClockFreeHertz(ModClockState& s,float hertz) noexcept {
    s.freeHertz=hertz;refreshModClockFrequency(s);
}
void resyncModClockPhase(ModClockState& s,const ModSourceClock* source) noexcept {
    if(!s.synced){
        const double position=double(s.freeHertz)*(source?source->seconds:0.)+double(s.phaseOffset);
        s.phase=float(position-std::floor(position));return;
    }
    std::int64_t residue=0;
    if(s.periodTicks>=1){
        const auto offset=std::int64_t(float(s.periodTicks)*s.phaseOffset);
        residue=(metronome::metronomeClockTicks(s.timer)+(offset-s.seekOriginTicks))%s.periodTicks;
        if(residue<0)residue+=s.periodTicks;
    }
    s.phase=float(double(residue)/double(s.periodTicks));
}
bool setModClockSynced(ModClockState& s,float value,const ModSourceClock* source) noexcept {
    const std::uint32_t next=value>.5f;
    if(next==s.synced)return false;
    s.synced=next;refreshModClockFrequency(s);resyncModClockPhase(s,source);return true;
}
bool setModClockNoteIndex(ModClockState& s,unsigned index) noexcept {
    static constexpr std::int64_t ticks[]{2000,3000,4000,4500,6000,8000,9000,
        12000,16000,18000,24000,32000,36000,48000,64000,72000,96000,
        128000,144000,192000,288000};
    if(index>=std::size(ticks))return false;
    s.periodTicks=ticks[index];refreshModClockFrequency(s);return true;
}
void resetModClockPhase(ModClockState& s) noexcept {s.phase=s.resetPhase;}
void setModClockSampleRate(ModClockState& s,float rate) noexcept {
    s.sampleRate=rate;if(s.freeHertz==0.f)s.freeHertz=1.f;
    refreshModClockFrequency(s);
    metronome::setMetronomeClockRate(s.timer,double(rate));
    refreshModClockFrequency(s);
}
void prepareModClock(ModClockState& s,float rate,float hertz) noexcept {
    s=ModClockState{};s.freeHertz=hertz;setModClockSampleRate(s,rate);resetModClockPhase(s);
}
std::uint32_t applyModClockContext32(ModClockState& s,const ModSourceClock* source) noexcept {
    if(source){
        if(source->resync){
            s.seekOriginTicks=metronome::metronomeClockTicks(s.timer)-source->quarterTicks;
            resyncModClockPhase(s,source);
        }
        if(metronome::setMetronomeClockBpm(s.timer,source->bpm))refreshModClockFrequency(s);
    }
    // The source seek event fires at the current frame and calls a no-op in
    //BeatTimerEngine. No external timer queue is exposed by this clock API.
    metronome::advanceMetronomeClockFrames(s.timer,32);return 32;
}
}
