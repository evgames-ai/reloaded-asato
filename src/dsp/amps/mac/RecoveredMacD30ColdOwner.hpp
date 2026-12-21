#pragma once
#include "RecoveredMacD30Owner.hpp"

namespace reloaded::dsp::amps::mac {

// Narrow OWN cold numerical seed from the retained965a constructor stores.
// Fresh live OWN owner only: caller initializes every byte, including metadata.
// Replaces operational fields of16 nodes, Raw4, explicit levels and gain tuples.
// Public/Mono targets[.5,.5,.5,.5,+0], inner4=.5, audio2=+0; dirty1 throughout,
// remaining0; only public Master3 steps256. Increments+0 except both audio−0.
// Raw4=.5; levels use bits3e361887/+0/3f8f9e4d. Gain tuples start Fs48000,
// ms20/100 and current/target/remaining all+0. Compensation+0 is a COLD SEED,
// not a prepared final gain. Discarded old operational values may be nonfinite.
//
// Preserves descriptors, ownerBytes, reserved fields and padding BYTES. No
// Source pointers/callbacks are copied. No model/neural/router argument or
// mutation, heap/locks/FPCR write, force, gain snap or audio processing.
// Not a whole Source constructor, defaults/descriptor loader, prepare or warm
// reset. Subsequent numerical prepare/presnap/force stages remain explicit.
void seedD30OwnerOperationalDefaults(D30OwnerState&) noexcept;

} // namespace reloaded::dsp::amps::mac
