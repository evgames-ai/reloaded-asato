#include "RecoveredMetronomeClock.hpp"
#include <algorithm>
#include <cmath>
namespace reloaded::dsp::metronome {
namespace {
std::int64_t divideRounded(std::int64_t value,std::int64_t denominator)noexcept{
    const auto half=denominator/2;return(value+(value<0?-half:half))/denominator;
}
}
std::int64_t metronomeClockTicks(const MetronomeClockState& s)noexcept{
    return s.baseTicks+divideRounded(std::int64_t(s.offsetFrames)*s.tempoScale,s.rateScale);
}
std::int64_t metronomeClockFrame(const MetronomeClockState& s)noexcept{return s.baseFrames+s.offsetFrames;}
bool setMetronomeClockBpm(MetronomeClockState& s,double bpm)noexcept{
    bpm=std::max(1.,std::min(1000.,bpm));if(!s.tempoDirty&&s.bpm==bpm)return false;
    const auto ticks=metronomeClockTicks(s);s.baseFrames+=s.offsetFrames;s.bpm=bpm;s.baseTicks=ticks;s.offsetFrames=0;s.tempoDirty=0;
    s.tempoScale=std::uint32_t(std::int64_t(std::round(bpm*2880000.)));return true;
}
void setMetronomeClockRate(MetronomeClockState& s,double rate)noexcept{
    const auto ticks=metronomeClockTicks(s);s.baseFrames+=s.offsetFrames;s.sampleRate=rate;s.baseTicks=ticks;s.offsetFrames=0;
    s.rateScale=std::uint32_t(std::int64_t(std::round(rate*3600.)));s.samplesPerMinute=rate*60.;s.tempoDirty=1;
}
void advanceMetronomeClockFrames(MetronomeClockState& s,std::uint32_t frames)noexcept{
    s.offsetFrames+=std::int32_t(frames);
    if(std::uint32_t(s.offsetFrames)>0xffffffu){const auto ticks=metronomeClockTicks(s);s.baseFrames+=s.offsetFrames;s.baseTicks=ticks;s.offsetFrames=0;}
}
std::int64_t metronomeTickFrame(const MetronomeClockState& s,std::int64_t ticks)noexcept{
    const auto due=s.baseFrames+divideRounded((ticks-s.baseTicks)*std::int64_t(s.rateScale),s.tempoScale);
    return std::max(due,metronomeClockFrame(s));
}
}
