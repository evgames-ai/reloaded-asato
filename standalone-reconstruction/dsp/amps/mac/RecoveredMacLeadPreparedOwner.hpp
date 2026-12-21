#pragma once
#include "RecoveredMacLeadOwnerControls.hpp"
#include "RecoveredMacLeadPath0Active.hpp"
#include "RecoveredMacLeadPath1Active.hpp"
#include <array>
#include <cstddef>
#include <type_traits>

namespace reloaded::dsp::amps::mac {
// Explicit typed, readonly models; no loader/object ABI, model cast or runtime
// association is inferred. The caller owns their lifetime and initialization.
struct LeadPreparedOwnerModels {
    const LeadFrontModelData& front0;
    const LeadBackModelData& back0;
    const LeadAlternateFrontModelData& front1;
    const LeadAlternateBackModelData& back1;
};

// OWN semantic state with defined bytes. Reuses each Active's neural/frame
// and two GainState objects: no duplicate operational gain states. Audio
// timings indices0/1 are path0/1; index2 is external Audio2. Selector's two
// fade timings/gains already live in controls.selector and remain separate.
// Zero/default construction is OWN storage, not Source cold/warm preparation.
struct LeadPreparedOwnerState {
    LeadOwnerControlState controls{};
    LeadPath0FrontControlValues front0{};
    LeadPath0BackControlValues back0{};
    LeadPath1FrontControlValues front1{};
    LeadPath1BackControlValues back1{};
    LeadPath0ActiveLevels levels0{};
    LeadPath1ActiveLevels levels1{};
    std::array<std::array<GainTiming,2>,3> audioTiming{};
    GainState externalOutputGain{},externalPolarityGain{};
    LeadPath0ActiveState path0{};
    LeadPath1ActiveState path1{};
};
static_assert(std::is_standard_layout_v<LeadPreparedOwnerState>
    &&std::is_trivially_copyable_v<LeadPreparedOwnerState>);
static_assert(sizeof(LeadPreparedOwnerState)==22392
    &&offsetof(LeadPreparedOwnerState,front0)==4344
    &&offsetof(LeadPreparedOwnerState,back0)==4380
    &&offsetof(LeadPreparedOwnerState,front1)==4404
    &&offsetof(LeadPreparedOwnerState,back1)==4440
    &&offsetof(LeadPreparedOwnerState,levels0)==4464
    &&offsetof(LeadPreparedOwnerState,levels1)==4472
    &&offsetof(LeadPreparedOwnerState,audioTiming)==4480
    &&offsetof(LeadPreparedOwnerState,externalOutputGain)==4528
    &&offsetof(LeadPreparedOwnerState,externalPolarityGain)==4540
    &&offsetof(LeadPreparedOwnerState,path0)==4552
    &&offsetof(LeadPreparedOwnerState,path1)==16128);

// Caller-preallocated transaction workspace. No allocation on entry. All Work
// bytes are overwritten before use; Work can change on success OR rejection.
struct LeadPreparedOwnerWork {LeadPreparedOwnerState staged{};};
static_assert(sizeof(LeadPreparedOwnerWork)==22392);

// One normal prepared Lead CONTROL tick after the caller's global public24:
// E13 -> M0 -> Front0x8 -> Raw21/conditionFront0 -> Back0x4/conditionBack0 ->
// Audio2p0 -> M1 -> Front1x8 -> Raw21/conditionFront1 -> Back1x4/conditionBack1
// -> Audio2p1 -> Audio2external. All four conditioners ALWAYS run, even with
// clean nodes. Only emitted inner callbacks update their delivered Raw/gains;
// never rebuild clean Raw8/Raw4 from the nodes' current fields. Source normal
// poll16a980c..16a9dcc and matching force order are separately pinned.
//
// Does not advance public24, run Active, reset/snap, apply gain audio, select a
// rendering path, process rings/fades or perform prepare. Both Active bodies
// repeat their own two conditions later; those passes must not be coalesced.
// External audio gains apply once after selection/mix, outside both Actives.
// Levels are preserved without reading; final runtime values remain explicit.
bool advancePreparedLeadOwner32(LeadPreparedOwnerModels,
    LeadPreparedOwnerState&,LeadPreparedOwnerWork&) noexcept;

// Separate numerical force of the same complete downstream order; emits every
// callback including clean nodes. Preserves increments/steps/metadata per the
// qualified force leaf. This is not Source whole prepare or a cold/warm seed.
bool forcePreparedLeadOwnerStages(LeadPreparedOwnerModels,
    LeadPreparedOwnerState&,LeadPreparedOwnerWork&) noexcept;

// Live initialized owner, Work and four models must be fully pairwise disjoint.
// Six full-span/overflow checks precede reads/copies. Model lifetime and valid
// references are caller preconditions. On every rejection OWNER and MODELS
// are byte-preserved; Work may hold a partial staged transaction.
// Inherits scalar guards; Raw8/category/Raw4 and selected embedding16 are
// checked before their own conditioner runs in Work. Finite active MLP/
// projection coefficients and intermediates remain caller preconditions:
// no full-model scan or late repair. Unread GRU weights/current/hidden/scratch,
// initialHidden, Back embeddings, levels and inactive tails may contain NaN.
// All GRU current coefficients/hidden/scratch, eight gain-current floats and timings/levels
// are preserved; only the documented targets/features/caches and scalar
// scheduling fields mutate. Front/Back callbacks can derive Inf from finite
// extremes. Success of this CONTROL pass is not Active/audio readiness.
// Source-static + independent OWN evidence only, no Original runtime, whole
// lifecycle, Native/app or full-chain qualification. No allocation or locks;
// Apple ARM64, inherited FPCR, no FPSR/errno/observer-order claims.
} // namespace reloaded::dsp::amps::mac
