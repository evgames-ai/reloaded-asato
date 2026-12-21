#pragma once
#include "AuxPrework.hpp"
#include "../mac_room_prepare_v1/WidePrepare.hpp"
#include <optional>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
// Bind twelve const references to EXISTING ScalarRecord::requested owners:
// Aux[0/1] => dryScale/dryPan; final[0..9] => the ten later Wide inputs.
// final[10] participates only in the required eleven-record table shape.
// Its requested value, callback, context and all other fields are not read.
// No requested float (including NaN payloads) is loaded by this binder.
//
// OWN admission checks live supplied view/table addresses, numeric extents,
// alignment and all thirteen nonnull, mutually disjoint whole records, with
// no table/view overlap. This is neither VM/accessibility/lifetime validation
// nor a Source layout, public parameter binding or global graph proof.
// Caller supplies initialized accessible objects and stable table identities;
// all record owners must outlive every returned view and be disjoint from
// prepared destinations and other protected administration. No async writer.
// Callbacks/contexts may legitimately change requested fields at their allowed
// times; the binder neither reads nor excludes any callback/context value.
//
// optional owns ONLY references. Copy construction retains the same owners;
// it does not copy requested values. A failure changes no input. The returned
// view must be used directly, without introducing persistent value mirrors.
std::optional<prep::WidePrepareControls> bindWideControls(
    const AuxPreworkState&,PreworkRecords<11> final11) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
