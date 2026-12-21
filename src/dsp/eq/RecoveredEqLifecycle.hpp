#pragma once
#include "RecoveredStereoEq.hpp"

namespace reloaded::dsp::eq {
// Fresh selected-bank lifecycle at the graph's48k rate: numeric constructor,
//57cea0 prepare, cold bypass request and11 private callbacks. Current gain and
// cutoff values retain the source's startup trajectory. This is not an
// existing-object reset or the public module/framework constructor.
// Native controls must already be snapped/clamped by the parameter binding.
// Fixed storage; no allocation. Existing EqBankState layout is unchanged.
void prepareEqBankSourceSelected48k(const EqBankParameters&,EqBankState&) noexcept;
}
