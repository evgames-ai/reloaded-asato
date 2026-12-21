#pragma once
#include "RecoveredMacLeadPreparedMixer.hpp"

namespace reloaded::dsp::amps::mac {
// Narrow normal965a cold operational seed, including the local constant-target
// overrides through16b7f3c. Caller supplies live initialized exclusive OWN
// storage: all unmodeled/metadata bytes belong to the caller and are preserved.
// This is NOT a complete Source constructor, final factory state, descriptor/
// model loader, whole fresh lifecycle or warm reset. No public24 or outer3
// Amp3 routing state is received or implicitly advanced.
//
// Writes exactly1992 semantic bytes:25 operational bytes in67 nodes, delivered
// Raw/pre/postGain120B, body levels16B, three Audio2 timing/gain pairs120B,
// selector49B and delay/branch/index12B. Metadata/default/min/max/skew/owners/
// reserved/opaque, all neural/frame/features/scratch bytes and history512 stay.
// Source physical layout/callback pointers are never copied or dereferenced.
//
// Dirty=1,remaining=0 in every node;steps0 except E0Master96. Group modes and
// target/current seeds follow the normal stores. Local overrides include E2
// target.25/current.5/increment-.25; E3 and four path Audio nodes increment-0;
// external Audio0 target/increment-5 with current+0. All other increments+0.
// The constant-zero Source inlined setters use FNEG(current), so generic
// setMacStarParameterTarget(0) is not a substitute for these signedzero bits.
//
// Front Raw is five .5 then three+0; Back Raw four .5. Derived curve gains
// start+0, not1. The four body levels use exact Source immediate words, not
// decimal approximations/libm recomputation. Source later normal callbacks in
// the qualified graph preserve these fields; runtime immutability not inferred.
// Audio output/polarity timings48000/20,48000/100, all gain fields+0; fades
//48000/50 and all+0. Selector/request/current/pending and ring fields start0.
// Duplicate selector request0 does NOT activate fade0; numerical prepare does.
// No history clear here, no prepare, snap, force, poll, conditioning, audio,
// heap/locks/FPCR write, model mutation or Native/app/full-chain admission.
void seedLeadOwnerOperationalDefaults(LeadPreparedMixerState&) noexcept;
} // namespace reloaded::dsp::amps::mac
