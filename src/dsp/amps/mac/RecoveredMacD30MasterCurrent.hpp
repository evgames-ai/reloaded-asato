#pragma once
#include "RecoveredMacD30Active.hpp"

namespace reloaded::dsp::amps::mac {

// Typed OWN delivery of the prepared965a16c5bfc..16c5d30 current callback.
// Writes only Raw4 slot2 and levels.compensationLinear. The first/last fields
// of levels and the other Raw4 slots are neither read nor validated.
//
// Current must be finite; NaN/Inf rejects before either write. Finite values
// outside[0,1], signedzero and smoother overshoots are preserved WITHOUT clamp.
// The11-pair curve uses height*offset before /width then +low, followed by
// .05f and ordinary libSystem __exp10f. Preserve the declining .8->.9 segment.
// Finite extreme negative current may overflow the intermediate curve to
// -Inf dB and produce zero linear gain, as the source arithmetic permits.
// This does not admit that extreme current into a finite neural computation.
//
// Caller supplies live initialized disjoint semantic objects, not Source ABI.
// No parameter tick/target, ramp, force, neural update, prepare/default/loader
// or automatic active processing. Inherits FPCR; tests cover FPCR0/FZ1, no
// errno/FPSR/observer-order qualification. No heap/locks or Original execution.
bool deliverD30MasterCurrent(float current,D30NativeControls& rawCurrent,
                             D30ActiveLevels& levels) noexcept;

} // namespace reloaded::dsp::amps::mac
