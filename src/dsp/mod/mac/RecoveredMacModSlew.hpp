#pragma once
#include "../RecoveredModControl.hpp"

namespace reloaded::dsp::mod::mac {
// Current ordinary five-mode graph, with supplied coefficients. No native
// constructor/coefficient preparation/public-instance identity is implied.
// Mode0 copies target words; unsigned modes>4 leave every byte untouched.
// Modes1..4 guard finite branch-used inputs and final values. False preserves
// the whole Slew packet; callers may already have committed an earlier prefix.
// RN-even, inherited FZ, no FPCR control writes; FPSR/traps are not certified.
bool advanceMacModSlew(ModSlewState&) noexcept;
}
