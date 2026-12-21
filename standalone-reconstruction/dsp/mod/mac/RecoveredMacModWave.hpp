#pragma once
#include "../RecoveredModControl.hpp"

namespace reloaded::dsp::mod::mac {
using ModWaveSine32=float(*)(float);
// Checked OWN logical shape0 adapter around the exact P129/P131 arithmetic.
// Finite source/offset[-2,2], previous[0,1], warp(-1,1), split(0,1),
// invert0..255, valid callback and disjoint output. No clamp or FPCR change.
// The rational fixture qualification uses RN-even/FZoff. Caller FZ is inherited;
// FZon integration checks cover only normal-or-zero intermediate arithmetic.
// Initial rejection preserves state/output. History is committed BEFORE the
// callback; invert is read afterwards. Late rejection preserves output only.
// The callback must return finite[-1,1] and preserve the other parameters.
// This is no native memory-layout, cold-state or system-sine fidelity claim.
bool sampleMacModWaveWithSine(float source,ModCosineWaveState&,float& output,
                              ModWaveSine32) noexcept;
bool sampleMacModWave(float source,ModCosineWaveState&,float& output) noexcept;
}
