#pragma once
#include "Prework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
// Source wrappers176a7bc/176aafc/176ae3c each visit seven outer controls,
// then two distinct IR updaters at Q+240 and Q+23c0. The selected updater
// identifies bank0/1/2 respectively; no native class layout is reproduced.
struct BankPreworkState {
    PreworkRecords<7> controls;
    cab::IRState& first;
    cab::IRState& second;
    const cab::AssetView& assets;
    unsigned bank;
};

// Reuses stepScalarRecord for seven outer visits and the existing qualified
// updateIR for BOTH child owners, passing
// (forceWord&1)!=0 to each child, as confirmed by their own bit0 tests. Their
// own three controls remain in IRState.controls and are not copied into the
// outer seven-record view.
//
// Accessible initialized stable view/table/asset descriptor, seven disjoint
// records and two distinct disjoint IR owners are caller requirements. These
// spans cannot overlap one another. Valid OWN callback contexts may refer to
// and modify later records or either IR owner; they cannot mutate the view,
// pointer table or immutable asset descriptor. Returned cells inherit the
// existing AssetView/updateIR domain and lifetime requirements. No native
// callback/default/instance binding, VM proof or Source ABI is supplied.
//
// Shape/bank admission precedes writes and does not read callback targets or
// asset contents. A child's unsupported result stops this OWN composition;
// outer callbacks, earlier child work and failure prefixes remain committed.
// Idle and updated are both supported normal completion. In particular the
// first child's return does not suppress the second child when it is idle.
// Local outer-record arithmetic admission/unsupported is stepScalarRecord's;
// children retain updateIR's existing finite/domain/alias and failure-prefix
// contract. No eager child-control prevalidation or extra dispatch is added.
bool bankPrework(const BankPreworkState&,std::uint32_t forceWord) noexcept;

// Literal1 compatibility wrapper.
bool bankPreworkForce1(const BankPreworkState&) noexcept;

// Concrete OWN adapter for one of PreworkProviders.modules. context must be
// a live BankPreworkState. Forward the original full forceWord; only the
// actual child's bool API converts it to bit0. Null context is unsupported.
// No default provider/state, source pointer, bank inference or fallback.
bool bankPreworkProvider(void* context,std::uint32_t forceWord) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
