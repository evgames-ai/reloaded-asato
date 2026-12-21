#pragma once
#include "../mac_cab_v1/IRUpdate.hpp"
#include "../mac_room_initialization_v1/FilterUpdate.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
namespace cab = ::reloaded::dsp::experimental::mac_cab_v1;
namespace init = ::reloaded::dsp::experimental::mac_room_initialization_v1;
namespace prep = ::reloaded::dsp::experimental::mac_room_prepare_v1;

// Read-only pointer tables over EXISTING mutable OWN records. The records can
// be scattered among their true semantic owners; neither their fields nor any
// filter/IR/gain/cache state is copied into this view. The exact static counts
// select the qualified local visits, not a generic native vector ABI.
template<std::size_t N>
using PreworkRecords = std::span<cab::ScalarRecord* const,N>;
struct PreworkState {
    PreworkRecords<31> first31;
    PreworkRecords<8> afterModules8;
    PreworkRecords<2> afterAuxiliary2;
    PreworkRecords<11> final11;
    init::FilterUpdateState& f2;
    init::FilterUpdateState& f1;
};

// Seven explicit OWN provider boundaries, never Source addresses or inferred
// module behavior. Each receives the SAME original full forceWord. A provider
// can update its admitted OWN state, including future records and filters, and
// return false for OWN unsupported. No default/noop provider is installed.
struct PreworkProvider {
    void* context=nullptr;
    bool (*call)(void*,std::uint32_t force) noexcept=nullptr;
};
struct PreworkProviders {
    // Actual direct order1765f00,5f10,5f20,5f30,5f40,5f50.
    std::array<PreworkProvider,6> modules;
    PreworkProvider auxiliary; // Actual1766064, after the eight records.
};

// One scalar visit shared with the separately qualified bank/Aux wrappers.
// Only forceWord bit0 selects force. Null callback skips every other field;
// ordinary dirty=false skips mode/count/current/requested/context as well.
// An eligible force, mode!=0 or count0 visit copies requested bits to current,
// clears dirty/count, then calls the held callback with fresh context. That
// snap arm consumes no current/increment and permits copied NaN/signed zeros.
// Otherwise one RN32 FADD(current,increment) precedes current/count-1 stores;
// dirty is retained even for count1->0. No epsilon/clamp/last-step target snap.
//
// OWN arithmetic admission: operands must be finite. Nonfinite operands return
// false BEFORE FADD; a nonfinite FADD result returns false AFTER that one FADD.
// Both cases leave this record unchanged and do not load context/call callback.
// The result-failure FADD may change FP status; no FP rollback is promised.
// Earlier completed records/provider effects stay committed. RN32 environment,
// initialized accessible OWN storage and normal-returning callbacks are caller
// requirements. This is explicit OWN unsupported outside the finite arithmetic
// domain, not a claim that Source validates these fields or clamps them.
//
// Callback is loaded when reached and held across prefix stores; context is
// loaded after those stores. Later visits read fresh fields after prior calls.
// No structural/context/VM validation or callback-effect/purity claim occurs.
// An optional OWN supportProbe is snapshotted with that reached context,
// after prefix writes, then called immediately after the callback. Its binding
// and context lifetime remain valid through the probe. Rebinding record
// metadata for future visits does not redirect this captured invocation.
// False stops traversal
// without rollback; skipped/null records never consult the probe or context.
bool stepScalarRecord(cab::ScalarRecord&,std::uint32_t forceWord) noexcept;

// Copy-only force1 compatibility primitive. Caller
// supplies a live accessible OWN ScalarRecord and a normal-returning OWN
// callback/context binding. NO structural/context/finite/VM validation occurs.
// Null callback reads only callback and changes nothing. Otherwise snapshot
// callback and requested bits, store current/dirty=false/remaining=0, load
// context AFTER these stores and invoke that callback with the saved bits.
// mode/increment/requested are not written by this primitive; the callback can
// mutate its permitted OWN state, so no final-value/purity claim follows.
// The same optional support probe can reject after the actual callback.
[[nodiscard]] bool forceScalarRecord(cab::ScalarRecord&) noexcept;

//31records ->6providers ->8records ->auxiliary ->2records ->11records ->F2 ->F1.
// Scalar visits use stepScalarRecord. The full original forceWord is forwarded
// unchanged to every provider and both existing FilterUpdate wrappers; only
// each callee's qualified bit0 test determines its own route. No finish/atomic
// release, prepare, extra scalar tick, hidden fallback or parent cadence is
// supplied. Callbacks can change their permitted fields and later OWN state,
// so an immediate prefix store is not a promised final-state value.
//
// OWN preconditions: initialized accessible live pointer tables/52 records,
// F2/F1 update/pair/network objects and stable administrative views/providers/
// dispatch/math. These object spans must be mutually disjoint; a larger owner
// may contain the separate subobjects. Tables/view/reference identities must
// remain stable. No concurrent mutation, escaping pointer or ABI/frame issue.
//
// Contexts MAY reference records, filters or other valid OWN states and mutate
// permitted fields, including future callback/target/context values. Their
// complete type/extent/lifetime/permissions are caller and callback premises;
// nullptr is valid when handled by that OWN function. No generic context-point
// exclusion, VM probing or claim of full context safety is made. Contexts must
// not mutate the protected administrative objects/tables or rebind references.
//
// Structural/missing-provider rejection precedes all mutation. A later scalar
// arithmetic, provider or filter false retains preceding stores/effects; return
// false, with no rollback or implicit retry. ScalarRecord callbacks are void
// and must return normally. FilterUpdate retains its existing finite numeric
// domain/provider conditions. Snap/copied NaN/signed-zero bits are otherwise
// valid here, independently of what a callback can consume. Ordinary FADD
// admission is lazy at each reached record, never an eager whole-group scan.
//
// true means conditional OWN completion. It does not close the seven provider
// effects, native callback/instance/public/cold/lifecycle binding or full25.
bool prework(const PreworkState&,const PreworkProviders&,std::uint32_t forceWord,
             const prep::FilterDispatch&,const init::FilterUpdateMath&) noexcept;

// Exact literal1 compatibility wrapper; copied-field behavior is unchanged.
bool preworkForce1(const PreworkState&,const PreworkProviders&,
                  const prep::FilterDispatch&,const init::FilterUpdateMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
