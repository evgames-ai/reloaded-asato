#pragma once
#include "RecoveredMacModClock.hpp"
#include "../RecoveredModTremolo.hpp"

namespace reloaded::dsp::mod::mac {
// Explicit OWN primary clock, outside the frozen Mono packet. Core phase and
// increment project the same logical fields as clock.phase/increment; the Core
// is authoritative at audio block entry. Exclusive initialized storage only.
struct MacModTremoloClockRuntime {
    MacModClockState clock;
    MacModClockTimeline timeline;
};
enum class MacModSyncPhaseOrder { tremolo,chorus };
// Strict >.5, including an unchanged-flag fast path. Changed synced C uses
// (current-origin)+offset; E uses (current+offset)-origin. Free ignores ticks.
bool setMacModPreparedClockSynced(MacModClockState&,const MacModClockTimeline&,
    float value,const ModSourceClock*,MacModSyncPhaseOrder) noexcept;
// Fresh OWN48k projection after forced controls. Not native constructor/warm
// preparation. Clock Fs, gain Fs and slew Fs remain separately owned fields.
bool prepareMacModTremoloClock48k(const ModTremoloCoreState&,MacModTremoloClockRuntime&) noexcept;
bool setMacModTremoloClockHertz(float,ModTremoloCoreState&,MacModTremoloClockRuntime&) noexcept;
bool setMacModTremoloClockSync(float,ModTremoloCoreState&,MacModTremoloClockRuntime&,const ModSourceClock*) noexcept;
bool setMacModTremoloClockNote(float,ModTremoloCoreState&,MacModTremoloClockRuntime&) noexcept;
// Context precedes all32 voice samples. Failures can retain a committed prefix.
bool beginMacModTremoloClockBlock(ModTremoloCoreState&,MacModTremoloClockRuntime&,const ModSourceClock*) noexcept;
bool processMacModTremoloClockedBlock32(float*,ModTremoloCoreState&,MacModTremoloClockRuntime&,const ModSourceClock*) noexcept;
}
