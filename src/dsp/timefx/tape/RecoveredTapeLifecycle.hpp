#pragma once
#include "RecoveredTapeCore.hpp"

namespace reloaded::dsp::timefx::tape {
// Shared pre-mutation guard for callers that also change outer state.
bool canPrepareTapeCoreNoAllocation(const TapeCoreState&,float sampleRate) noexcept;
// Original61e190, restricted to the already-allocated, matching-rate branch.
// All storage must be bound. Refuses invalid/mismatched rate/ring/readers or
// shape before mutation; no allocation, release, pointer rebinding or cold
// initialization. The arena, SAT DC/recurrent state, table indices, reader
// positions, primary ring cursor and feedback gain are deliberately retained.
bool prepareTapeCoreNoAllocation(TapeCoreState&,TapeSaturationArena&,float sampleRate) noexcept;

// Original61e000 in-place reset. Requires valid bound storage. This clears
// the two rings/feedback, gate envelope, band histories and selected gain
// ramps, but preserves the wow/flutter MODEL, arena, SAT DC/recurrent state,
// SAT wet/dry startup/ramp state and all reader/primary-cursor positions.
// This is not cold initialization or recovery from nonfinite DSP history.
void resetTapeCoreSource(TapeCoreState&,TapeSaturationArena&) noexcept;
}
