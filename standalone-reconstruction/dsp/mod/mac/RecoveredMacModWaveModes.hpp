#pragma once
#include "../RecoveredModControl.hpp"
#include <cstdint>

namespace reloaded::dsp::mod::mac {
// Actual five modes reached by the private selector. These extra parameters
// represent supplied native R18/R28 values for mode3; no native layout or
// constructor/public/cold identity follows from their OWN defaults.
struct MacModWaveModeParameters {
    std::uint32_t mode=0;
    float triangleGate=0.f,triangleExponent=1.f;
};
using MacModWaveModeSine32=float(*)(float,void*) noexcept;
using MacModWaveModePower32=float(*)(float,float,void*) noexcept;
struct MacModWaveModeProviders {
    MacModWaveModeSine32 sine=nullptr;
    MacModWaveModePower32 power=nullptr;
    void* context=nullptr;
};
// RN32 per operation, explicit Source FMA only. Supports modes0/3/4/5/6.
// Checks finite branch-used fields, but accepts finite split/warp endpoints
// and outlying values when the selected result is finite. Only required
// providers are checked. Ignores unused fields and the high invert bytes.
// History commits before providers; LOW BYTE invert is read freshly after
// them. False preserves output, but may follow committed history/callbacks.
// Output must be disjoint from state. Inherits FPCR; FPSR/traps/errno and
// Source loaded-provider fidelity are unqualified. Existing APIs unchanged.
bool sampleMacModWaveModeWithProviders(float source,ModCosineWaveState&,
    const MacModWaveModeParameters&,float& output,MacModWaveModeProviders) noexcept;
bool sampleMacModWaveMode(float source,ModCosineWaveState&,
    const MacModWaveModeParameters&,float& output) noexcept;
}
