#pragma once
#include "RecoveredModMono.hpp"
#include "RecoveredModClock.hpp"

namespace reloaded::dsp::mod {
// Opt-in cold/recovery composition for the fixed48000Hz graph. Preserves the
// legacy prepareModMono and PE/default profiles. Rebuilds owned state/clock;
// does NOT reproduce a warm source prepare or preserve running histories.
// Validates all controls BEFORE any mutation: finite native rate/intensity
// [0,1], integral mode0/1/2, output[-24,24]dB and bypass0/1. False leaves both
// state and clock byte-for-byte untouched, including aliased state.controls.
//
// Adds the source initial MODEL-selection order: cold requested/current0,
// one-hot model0 gains, then Mode setter+force delivery. Mode1/2 therefore
// requests model1 while model0 fades out using its50ms source smoother.
// Reuses the qualified cold Chorus helper without phase/clock adjustments.
// Other Mono/Tremolo/output/bypass preparation policies remain the existing
// composition: this is not a full outer constructor/prepare qualification.
//
// Retained prepared-Mac observation supports Mode2/Fs48000 at0/128/256 samples
// for public Mode and model gains only. Other modes/controls are static-derived
// or own regressions, not additional Mac observations or audio admission.
[[nodiscard]] bool prepareModMonoSourceInitial48k(const ModMonoControls&,
    ModMonoState&,ModClockState&) noexcept;
// Same cold selector/force sequence, with Mac gain controls from the first
// target event. Does not access or prepare a Mac C runtime sidecar.
[[nodiscard]] bool prepareModMonoSourceInitialMac48k(const ModMonoControls&,
    ModMonoState&,ModClockState&) noexcept;
}
