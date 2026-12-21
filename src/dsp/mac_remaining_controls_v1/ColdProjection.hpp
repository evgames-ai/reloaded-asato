#pragma once
#include "Controls.hpp"

namespace reloaded::dsp::experimental::mac_remaining_controls_v1 {
// ONLY the observed local numeric stores for the remaining23 scalar records,
// filter duration words, R202=0 and R208=1. The R200/R201/R204 inputs and all
// other DSP/history/cache/filter fields are preserved. Callback/context/probe
// bindings are preserved. This is not the complete filter constructor, public
// default/restore projection or final native cold state after opaque calls.
// Structural/identity admission precedes every write; no FP work occurs.
bool projectLocalRemainingCtor(const ControlState&) noexcept;
}
