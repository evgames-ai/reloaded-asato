#pragma once
#include "RecoveredTapeDelay.hpp"

namespace reloaded::dsp::timefx::tape {
// Original61c7b0 on an existing bound controller object. This prepares the
// current DSP fields, before the caller forces pending control targets.
// Uses the core matching-rate/no-allocation guard before any mutation.
// It does not initialize cold defaults, force callbacks, read a clock,
// resize/rebind storage, or mark a framework module active.
bool prepareTapeDelayExisting(TapeDelayObject&,TapeSaturationArena&,float sampleRate) noexcept;

// Cropped DSP effects of original61fcf0 (Impl+3e0 is this object). Preserves
// controls, coefficients, rate, cursor positions, Tap/transport flags and
// the retained core/SAT/wow state specified by resetTapeCoreSource.
// Caller supplies already bound valid storage. Release61fe10 additionally
// clears the framework Impl+28 active byte; that byte is outside this API.
void resetTapeDelaySource(TapeDelayObject&,TapeSaturationArena&) noexcept;
}
