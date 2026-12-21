#pragma once
#include "RecoveredModChorus.hpp"
#include "RecoveredModClock.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <type_traits>

namespace reloaded::dsp::mod::clocked_reference {
constexpr unsigned maxBlocks=64;
struct Step {
    ModSourceClock source;
    std::array<float,32> audio{};
    float nativeRate=.5f,intensity=.5f;
    std::uint32_t hasContext=1,marker=0;
};
struct Case {
    std::uint32_t id=0,scenario=0,blocks=1,seed=0;
    ModChorusState chorus;
    ModClockState clock;
    std::array<Step,maxBlocks> steps;
};
static_assert(sizeof(ModChorusState)==16960&&alignof(ModChorusState)==4);
static_assert(std::is_trivially_copyable_v<ModChorusState>);
static_assert(sizeof(Step)==176&&sizeof(Case)==28360);

// ModChorusState consists exclusively of32-bit scalars/arrays and its
// asserted size equals the sum of the documented fields; it has no padding
// or process pointers. ModClockState has padding: serialize its fields.
inline void writeClock(std::ostream& out,const ModClockState& s){
    const auto write=[&](const auto& v){out.write(reinterpret_cast<const char*>(&v),sizeof(v));};
    const auto& c=s.timer;
    write(c.sampleRate);write(c.bpm);write(c.samplesPerMinute);
    write(c.rateScale);write(c.tempoScale);write(c.tempoDirty);
    write(c.baseTicks);write(c.baseFrames);write(c.offsetFrames);
    write(s.seekOriginTicks);write(s.sampleRate);write(s.freeHertz);write(s.syncHertz);write(s.phaseOffset);
    write(s.synced);write(s.periodTicks);write(s.phase);write(s.increment);write(s.resetPhase);
}
constexpr unsigned clockBytes=104;
constexpr unsigned snapshotBytes=16+32*4+sizeof(ModChorusState)+clockBytes;
inline void writeSnapshot(std::ostream& out,std::uint32_t id,std::uint32_t block,std::uint32_t marker,
                          const std::array<float,32>& audio,const ModChorusState& chorus,const ModClockState& clock){
    const std::array<std::uint32_t,4> header{{id,block,marker,0x6071c0}};
    out.write(reinterpret_cast<const char*>(header.data()),sizeof(header));
    out.write(reinterpret_cast<const char*>(audio.data()),sizeof(audio));
    out.write(reinterpret_cast<const char*>(&chorus),sizeof(chorus));
    writeClock(out,clock);
}
}
