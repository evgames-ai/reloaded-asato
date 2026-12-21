#pragma once
#include "../metronome/RecoveredMetronomeClock.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::mod {
// Original context at Chorus+3c8. Mod ignores playing; resync is a pulse.
struct ModSourceClock {
    std::uint8_t playing=0,resync=0;
    std::array<std::uint8_t,6> reserved{};
    double bpm=120.,seconds=0.;
    std::int64_t quarterTicks=0; //48000 ticks per quarter note.
};
static_assert(sizeof(ModSourceClock)==32&&offsetof(ModSourceClock,bpm)==8&&
              offsetof(ModSourceClock,seconds)==16&&offsetof(ModSourceClock,quarterTicks)==24);

// Semantic state of606260/606350/6063c0. The embedded BeatTimerEngine has
// no external timers in this profile; its seek notification is a source no-op.
struct ModClockState {
    metronome::MetronomeClockState timer;
    std::int64_t seekOriginTicks=0;
    float sampleRate=48000.f,freeHertz=0.f,syncHertz=0.f,phaseOffset=0.f;
    std::uint32_t synced=0;
    std::int64_t periodTicks=48000;
    float phase=0.f,increment=0.f,resetPhase=0.f;
};

// Owned fresh state with selected frequency; not the commercial constructor.
// Finite Fs[8000,192000], finite frequency and representable integer products
// are preconditions. Native public free frequency is[.69,7.19]. The source
// tempo setter clamps finite BPM to[1,1000]; phase offsets/seeks can be negative.
void prepareModClock(ModClockState&,float sampleRate=48000.f,float freeHertz=1.f) noexcept;
void setModClockSampleRate(ModClockState&,float sampleRate) noexcept;
void refreshModClockFrequency(ModClockState&) noexcept; //606350
void setModClockFreeHertz(ModClockState&,float freeHertz) noexcept;
void resyncModClockPhase(ModClockState&,const ModSourceClock*) noexcept; //606260
bool setModClockSynced(ModClockState&,float value,const ModSourceClock*) noexcept; //606510
// Private note0..20; the public note callback adds7 to its0..13 value.
// Rejected indices leave state unchanged. Valid native table values are exact.
bool setModClockNoteIndex(ModClockState&,unsigned privateIndex) noexcept; //606550
void resetModClockPhase(ModClockState&) noexcept; //607040 phase=resetPhase only.

//6063c0: optional resync using PREVIOUS freeHertz, tempo update, then32 timer
//frames. Does not advance oscillator phase. Caller subsequently copies phase
//to its reported phase, sets the new freeHertz, renders its existing LFO and
//writes the resulting phase back. A null context is the source's free clock.
std::uint32_t applyModClockContext32(ModClockState&,const ModSourceClock*) noexcept;
}
