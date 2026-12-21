#pragma once
#include "AuxPrework.hpp"
#include "BankPrework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
struct BoundPreworkState {
    PreworkState& common;
    // Actual six direct receiver order: bank0,1,2, then bank0,1,2 again.
    std::array<BankPreworkState*,6> banks;
    AuxPreworkState& auxiliary;
};

// Replace all seven generic PreworkProviders with the actual qualified OWN
// bank and auxiliary implementations. No callback/default/state is invented.
// All owner/view/table/descriptor lifetimes and identities remain caller-owned.
// The global graph must have disjoint mutable record/filter/IR owners at the
// distinct Source receiver roles, and immutable stable administrative data.
// Sharing the immutable AssetView across banks is permitted. Callback contexts
// retain their normal permissions to change later owned fields, not bindings.
// This function checks six bank identities/order before running; each invoked
// component performs its own documented shape admission. It does NOT perform
// a global object/lifetime/VM proof or grant native factory/public equivalence.
// The original full forceWord reaches common records, all seven actual
// adapters and both filters. A later false retains the same already completed
// prefixes as prework; no whole-graph rollback or extra dispatch is supplied.
bool boundPrework(const BoundPreworkState&,std::uint32_t forceWord,
                  const prep::FilterDispatch&,const init::FilterUpdateMath&) noexcept;
// Literal1 compatibility wrapper.
bool boundPreworkForce1(const BoundPreworkState&,const prep::FilterDispatch&,
                       const init::FilterUpdateMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
