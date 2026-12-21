#pragma once
#include "Prework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
// Two existing scalar records from actual16f9164. There is no
// native0x40-byte layout, implicit callback/default or extra numeric state.
struct AuxPreworkState {PreworkRecords<2> controls;};

// Visit first record, then freshly visit the second record, selecting force
// only by forceWord bit0. The actual second nonnull edge is an indirect tail
// branch; only its ordinary OWN completion
// is represented. Reuses the same bit-preserving primitive as the main and
// bank routes. A null callback never reads its other fields.
//
// The accessible initialized stable view/table/two distinct record objects
// must be disjoint. Valid OWN contexts may mutate later record fields but
// cannot rebind or mutate administrative objects. Each step retains the lazy
// skip, raw snap and finite RN32 arithmetic admission of stepScalarRecord;
// a failed first step stops before the second, with prior effects retained.
// No general context/VM safety or native ABI proof is provided.
bool auxPrework(const AuxPreworkState&,std::uint32_t forceWord) noexcept;
// Literal1 compatibility wrapper.
bool auxPreworkForce1(const AuxPreworkState&) noexcept;
bool auxPreworkProvider(void* context,std::uint32_t forceWord) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
