#pragma once
#include "../RecoveredD30.hpp"

namespace reloaded::dsp::amps::mac {

// Immutable OWN semantic model, statically bound to the selected prepared965a
// D30 coefficient loads: all14,609 coefficient words match the existing data
// exactly, including the separate Source+0 outputBias. initialHidden48 is an
// OWN compatibility field containing+0, matching the selected neural reset;
// it is NOT another Source model field or48 additional model coefficients.
//
// This typed object is not a Source object ABI or dynamic loader/lifecycle.
// Returns the same const reference within this binary for its full lifetime.
// Compile-time data only: no PE/Mach-O file, commercial code, model copy,
// normalization, FPCR write, allocation, locks or initialization guard at runtime.
// Does not prepare neural/owner/gains or select an app/Native runtime profile.
const D30ModelData& macD30ModelData() noexcept;

} // namespace reloaded::dsp::amps::mac
