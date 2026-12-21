#pragma once
namespace reloaded::dsp::mod {
// Numeric property converter141862d00 reached by ParamMappingRemapped.
// XML modSpeed has physical range[.69,7.19], interval0 and default skew1.
// First stage: unquantized normal from the physical property range.
float normalizeModSpeedProperty(float physicalPropertyValue) noexcept;
// Final native target:142130f50→142130ed0 snaps that normal to .01f,
// exactly as the runtime registry initializer1421702a0 specifies. This is
// different from the DSP handler's steps0 (no block interpolation).
// Native rate[0,1] is later mapped by modRateHertz's five points. Arithmetic
// is float after double→float conversion; qualified finite inputs/clipping.
float modSpeedPropertyToNativeRate(float physicalPropertyValue) noexcept;
}
