#pragma once
#include <cstdint>
namespace reloaded::dsp::metronome {
// Recovered4a2ed0/4a2f40/4a3000 clock. One quarter note=48000 ticks.
// Sample counters replace no OS service: the source is itself integer math.
struct MetronomeClockState {
    double sampleRate=48000.,bpm=120.,samplesPerMinute=2880000.;
    std::uint32_t rateScale=172800000,tempoScale=345600000;
    std::uint32_t tempoDirty=1;
    std::int64_t baseTicks=0,baseFrames=0;
    std::int32_t offsetFrames=0;
};
std::int64_t metronomeClockTicks(const MetronomeClockState&)noexcept;
std::int64_t metronomeClockFrame(const MetronomeClockState&)noexcept;
// Complete source setter domain1..1000BPM; source clamps. Public product
// controls are40..240. Inputs must be finite and rate positive before calls.
bool setMetronomeClockBpm(MetronomeClockState&,double bpm)noexcept;
void setMetronomeClockRate(MetronomeClockState&,double sampleRate)noexcept;
// Source604140 counter/rebase policy, called after a rendered subrange.
void advanceMetronomeClockFrames(MetronomeClockState&,std::uint32_t frames)noexcept;
// Source5f23a0 conversion from a tick-domain event to its audio frame boundary.
std::int64_t metronomeTickFrame(const MetronomeClockState&,std::int64_t ticks)noexcept;
}
