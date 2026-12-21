#pragma once

namespace reloaded::dsp::experimental::mac_room_v1 {
// OWN provider for the actual one-float call. Selected-CF static metadata
// identifies1ed43f4 as_sinf, libSystem ordinal21 (v89 accepted result review).
// This calls the platform math function, never a Source/extracted address.
// Conforming dynamic binding and inherited RN/FP environment are premises;
// this is not an observation of Source runtime binding, purity or cold state.
// False preserves the caller output scalar. Context is unused.
bool systemSine(void*,float phase,float& result) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_v1
