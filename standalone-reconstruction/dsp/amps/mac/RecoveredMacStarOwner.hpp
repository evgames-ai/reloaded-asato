#pragma once
#include "RecoveredMacStarParameter.hpp"
#include "RecoveredMacStarCore.hpp"
#include "RecoveredMacGainControls.hpp"
#include <array>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// OWN semantic storage, not a Mac ABI, constructor or lifecycle. The caller
// explicitly initializes EVERY field and prepares the model/neural state.
// Logical callbacks are always present; node.ownerBytes remain opaque data.
// publicStar/mono order: gain,master,treble,middle,bass,presence,Eq,outputDb.
// inner/nativeCurrent order: gain,treble,middle,bass,presence,master,Eq.
// audio order: outputDb,polarity. No public polarity property is invented.
struct StarOwnerState {
    std::array<StarParameter64,8> publicStar,mono;
    std::array<StarParameter64,7> inner;
    std::array<StarParameter64,2> audio;
    StarNativeControls nativeCurrent;
    float compensationLinear;
    GainTiming outputTiming,polarityTiming;
    GainState outputGain,polarityGain;
};
static_assert(std::is_standard_layout_v<StarOwnerState>
              &&std::is_trivially_copyable_v<StarOwnerState>
              &&sizeof(StarOwnerState)==1672);

// All APIs require the explicitly prepared structural profile:
// public Eq/mono Eq mode1, others0; public steps0; mono Master steps96,
// others0; inner mode0/steps0; audio output mode0,polarity mode2,steps0.
// Old remaining>0 at steps0 is admitted. Finite operational node/scalar/gain/
// timing fields are own boundary guards; declared metadata/opaque bytes are
// preserved, never interpreted. No snap/clamp/quantization or defaults loader.
// Rejects atomically before owner/neural mutation. No heap, locks or FPCR write.

// Event setter, not a polled snapshot. Physical inputs have already passed the
// caller's descriptor conversion. Own guards: six knobs[0,1], raw Eq[0,2],
// outputDb finite only. Clean duplicates do not invent dirty events; a dirty
// duplicate retains the raw primitive's restart semantics. No conditioner.
bool setPublicNativePhysicalTarget(StarOwnerState&,std::uint32_t id5to12,
                                   float physicalValue) noexcept;

// One32-frame CONTROL tick, including inactive Star: public8 -> mono8
// (Master96) -> inner7 -> unconditional conditioner tail -> audio2 callbacks.
// No audio processing. Hidden,current condition,recurrent scratch,audio-gain
// current are untouched; gain remaining is only scheduled, never decremented.
// Prepared finite valid model/neural state and finite conditioner results are
// caller preconditions; owner/model/neural must be disjoint. Native CURRENT7
// retains Master overshoots without clamp; compensation uses normal __exp10f.
//
// OWN atomicity: audio2 callbacks are pre-evaluated in owner staging BEFORE
// the real conditioner mutation, since their inputs/state are independent.
// Final state/dependencies match the explicit finite composition; original
// sideeffect/FPSR/errno/callback-observer order is NOT claimed. No observer hook.
bool advanceOwner32(StarOwnerState&,const StarModelData&,StarCoreState&) noexcept;

// Split phases for a caller-owned global public24 transaction. Public32 advances
// public8 and dispatches Mono target setters, without advancing Mono currents,
// Raw7, gains or neural state. Downstream32 preserves every public byte and
// advances Mono8 -> inner7 -> unconditional conditioner -> audio2. Star Master96
// advances only downstream. Both retain the complete prepared-owner guard;
// downstream also retains the model/neural disjoint and finite-math contract.
// Each entry is atomic from ITS own entry state, so accepted Public32 changes
// survive a subsequent rejected Downstream32. Global rollback needs outer Work;
// advanceOwner32 remains a single transaction. No quantum deduplication.
bool advanceOwnerPublic32(StarOwnerState&) noexcept;
bool advanceOwnerDownstream32(StarOwnerState&,const StarModelData&,StarCoreState&) noexcept;

// Separate stages for future explicit prepare ordering, NOT a prepare/reset.
// Each forces every node in that stage even when dirty0, preserves the forced
// node's increment/steps/metadata/opaque bytes, and dispatches only that stage's
// callbacks/setters. They do not advance/force later stages automatically.
bool forceOwnerPublic8(StarOwnerState&) noexcept;
bool forceOwnerMono8(StarOwnerState&) noexcept;
// Inner force includes its unconditional conditioner tail; never resets core.
bool forceOwnerInner7(StarOwnerState&,const StarModelData&,StarCoreState&) noexcept;
bool forceOwnerOutputPolarity2(StarOwnerState&) noexcept;

// OWN composition over source-static primitives and retained leaf proofs,
// not new original-owner runtime or whole amp/full-chain qualification.
// Compile -fno-fast-math -ffp-contract=off; conditioner -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
