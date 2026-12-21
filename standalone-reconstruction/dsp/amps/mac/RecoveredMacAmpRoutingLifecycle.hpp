#pragma once
#include "RecoveredMacAmpRouting.hpp"

namespace reloaded::dsp::amps::mac {

// Bounded cold operational stores16b7d98..16b7ddc, with the separately closed
// default Lead no-change path for delay/index0. Fresh OWN sidecar only: writes
// three{Fs48000,ms50,current+0,target+0,remaining+0}, requested/current/pending0
// and all three delay/index pairs0. Preserves histories and padding without
// reading them. Own fresh-storage zero policy is separate; no whole ctor,
// restored preset, one-hot seed, warm reset or source cold-history claim.
void seedMacAmpRoutingOperationalFields(MacAmpRoutingState&) noexcept;

// Numeric prepare barrier16bc6a4..16bc774 ONLY, before public selector force.
// Reads existing requested and three old targets. Stages epsilon-selected
// one-hot targets, then commits currentModel<-existingrequested, new Fs,
// selected target/current and positive-zero countdowns before clearing all
// three histories. Within epsilon3727c5ac, old target BITS are retained.
// Preserves ms/requested/pending/delays/indices/padding without inspecting them.
//
// OWN guards ONLY: explicit sampleRate finite and positive, requested<3,
// old targets finite; rejected calls do not mutate state. Bitwise finite/
// positive classification is independent of caller FZ for subnormal Fs.
// Discarded old Fs/current/currentModel/countdowns and preserved unread fields
// may contain arbitrary initialized bits. This does NOT certify that the
// resulting state is valid for the separate scheduler/router process API.
// No selector callback/scheduler/clock/audio/model preparation is included.
// Inherits FPCR; no allocation, locks or FPCR writes. Compile without fast-math
// and with floating-point contraction disabled. Not whole prepare/restore.
bool snapMacAmpRoutingForPrepare(MacAmpRoutingState&,
                                 float sampleRate) noexcept;

} // namespace reloaded::dsp::amps::mac
