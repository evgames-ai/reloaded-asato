#pragma once

namespace reloaded::dsp {
// Scalar dispatch-0 path of CRT tanf at 0x142195a70, reached by filter
// trampoline 0x1404b7c40. Bounded finite radians [-16,16], nearest rounding,
// no FMA. Other inputs use platform libm and are not claimed bit-equivalent.
// Return values only: FP exception flags/errno and other dispatches unqualified.
float crtFilterTan(float radians) noexcept;

// Reuse the already recovered EQ scalar paths at 0x142193090/0x142194b30.
// Qualified finite angles [0,float(2*pi)], including signed zero, dispatch0;
// elsewhere host libm. Return values only; other dispatches/FP flags unqualified.
// Implemented beside the original bounded port in RecoveredEqLeaf.cpp.
float crtFilterSin(float radians) noexcept;
float crtFilterCos(float radians) noexcept;
}
