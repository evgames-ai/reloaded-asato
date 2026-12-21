#pragma once
#include "RecoveredMacAmpNetworkCore.hpp"
#include "RecoveredMacD30Conditioner.hpp"

namespace reloaded::dsp::amps::mac {

// Typed core and OWN conditioner composition:384 retained Original core records
// match in Native/ASan. No Mac object/loader, public control, whole-amp or
// Native runtime qualification follows from this finite numerical corpus.
// Same initialized finite model/state/math,32samples, exclusive/nonalias
// preconditions as the common core. Input==output is allowed; other audio
// spans are disjoint. The whole model/state and controls are disjoint from
// audio and from each other. No cast/copy to a Star aggregate or Source ABI.
//
// Core only: typed references model.network,state.condition,state.recurrent.
// Does not read/write the D30 features/hyperScratch suffix or update controls.
void processD30CoreBlock32(const float* input, float* output,
                          const D30ModelData& model, D30State& state) noexcept;

// Raw4 slot order is the existing D30NativeControls, not inferred public names.
// Calls the existing Mac conditioner first. If it rejects Raw4, returns false
// before any core/output action (the conditioner guard preserves state).
// On success calls the core and returns true. No extra validation, rollback,
// normalization, default/control mapping, prepare/reset, gains or Native change.
bool processD30ConditionedCoreBlock32(const D30NativeControls& controls,
                                     const D30ModelData& model, D30State& state,
                                     const float* input, float* output) noexcept;

} // namespace reloaded::dsp::amps::mac
