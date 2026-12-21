#pragma once
#include "../RecoveredModControl.hpp"

namespace reloaded::dsp::mod::mac {
using MacModSlewPowerFunction=float(*)(float,float,void*) noexcept;
// Ordinary primary-slew Fs update, with supplied configuration/history.
// Only Fs and the five derived coefficients change. False preserves the packet.
// The flag is its LOW BYTE. Unused timeScale and old coefficients are ignored.
// RN32 per operation, no contraction; FPCR inherited. FPSR/traps/errno excluded.
// The default dependency is current ordinary system powf. Static import naming
// does not establish a native loaded binding, public/cold identity or fidelity.
bool prepareMacModSlewCoefficients(float sampleRate,ModSlewState&) noexcept;
// A conforming callback preserves the packet/FPCR; accepted cases call UP then
// DOWN. Exposes argument/composition tests without claiming a powf oracle.
bool prepareMacModSlewCoefficientsWithPower(float sampleRate,ModSlewState&,
    MacModSlewPowerFunction,void*) noexcept;
}
