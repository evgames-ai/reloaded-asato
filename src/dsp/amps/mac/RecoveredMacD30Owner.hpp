#pragma once
#include "RecoveredMacStarParameter.hpp"
#include "RecoveredMacD30MasterCurrent.hpp"
#include "RecoveredMacGainControls.hpp"
#include <array>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// OWN semantic storage, not a Source ABI, constructor, defaults or lifecycle.
// The caller explicitly initializes every field and prepares model/neural data.
// StarParameter64 is only the shared semantic node primitive: no Star model,
// state, gain mapping or Master curve is used. All callbacks logically exist;
// node ownerBytes/reserved/descriptor fields remain opaque, never dereferenced.
// Public/Mono indices0..4 map to Raw4[0,3,1,2], then output dB. Audio order is
// output dB,polarity; no public polarity property is invented.
struct D30OwnerState {
    std::array<StarParameter64,5> publicD30,mono;
    std::array<StarParameter64,4> inner;
    std::array<StarParameter64,2> audio;
    D30NativeControls nativeCurrent;
    D30ActiveLevels levels;
    GainTiming outputTiming,polarityTiming;
    GainState outputGain,polarityGain;
};
static_assert(std::is_standard_layout_v<D30OwnerState>
              &&std::is_trivially_copyable_v<D30OwnerState>);

// Prepared profile: public modes0 and steps[0,0,0,256,0]; Mono5/inner4
// modes0,steps0; audio modes[0,2],steps0. Old remaining>0 at steps0 is legal.
// Every entry checks finite operational node/current/level/gain/timing fields.
// These are OWN structural guards, not Source normalization or range clamps.
// Declared descriptor fields and opaque bytes are preserved without inspection.
// All rejection paths preserve the entire owner and neural objects. No heap,
// locks, FPCR changes, implicit force/reset, model loading or Native selection.

// Physical EVENT at D30 public id0..4, after any external descriptor conversion.
// No range clamp/quantization; rejects nonfinite input/computed increment.
// A dirty duplicate restarts public Master256; a clean duplicate does not.
// Does not dispatch callbacks or update the conditioner.
bool setPublicNativePhysicalTarget(D30OwnerState&,std::uint32_t id0to4,
                                   float physicalValue) noexcept;

// One32-frame CONTROL tick, even when the D30 audio body is inactive:
// public5 -> Mono5 -> inner4 -> unconditional conditioner -> audio2.
// Only public Master3 has256 steps. Its final FADD leaves dirty set; the next
// tick emits the exact target. Raw4 currents (including overshoots) are direct.
// Neither recurrent state nor current conditioning/audio gains are advanced.
// Gain callbacks only schedule their separate FLOAT countdowns.
//
// Caller: finite initialized model/neural data, finite conditioner arithmetic,
// pairwise-disjoint live owner/model/neural. No full-model scan/late repair.
// OWN atomicity stages the owner and pre-evaluates independent audio callbacks
// BEFORE mutating neural. Final state/dependencies match Source order; errno,
// FPSR and callback-observer sideeffect order are outside this qualification.
bool advanceOwner32(D30OwnerState&,const D30ModelData&,D30State&) noexcept;

// Split control phases for a caller-owned global public24 transaction. Public32
// advances public5 and dispatches Mono target setters only; it never advances
// Mono currents or neural state. Downstream32 preserves every public byte and
// advances Mono5 -> inner4 -> unconditional conditioner -> audio2, using the
// same prepared/disjoint/finite-arithmetic contract as advanceOwner32. D30
// Master256 advances only in Public32. No quantum deduplication is implicit.
// Each entry is atomic from ITS entry state. A successful Public32 remains
// committed if a subsequent Downstream32 rejects; global rollback needs outer
// Work staging. The combined advanceOwner32 retains its single transaction.
bool advanceOwnerPublic32(D30OwnerState&) noexcept;
bool advanceOwnerDownstream32(D30OwnerState&,const D30ModelData&,D30State&) noexcept;

// Explicit separate force stages, not a Source prepare/reset. Force dispatches
// every node even when dirty0; preserves its increment,steps and opaque fields.
// Only that stage's callbacks run; no automatic downstream force/advance.
bool forceOwnerPublic5(D30OwnerState&) noexcept;
bool forceOwnerMono5(D30OwnerState&) noexcept;
// Includes the unconditional conditioner tail, never resets the neural core.
bool forceOwnerInner4(D30OwnerState&,const D30ModelData&,D30State&) noexcept;
bool forceOwnerOutputPolarity2(D30OwnerState&) noexcept;

// Source-static wiring + qualified OWN leaves is not new Original-owner
// runtime parity, Source prepare/loader qualification, whole amp or full chain.
// Compile -fno-fast-math -ffp-contract=off; conditioner -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
