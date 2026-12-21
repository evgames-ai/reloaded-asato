#pragma once
#include "BoundPrework.hpp"
#include "Finish.hpp"
#include "WideControls.hpp"
#include "../mac_room_initialization_v1/BasePrepare.hpp"
#include "../mac_room_initialization_v1/ChannelPrepare.hpp"
#include <optional>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
struct WideGraphState {
    prep::WidePrepareState& wide;
    init::BasePrepareState& base;
    std::array<init::ChannelPrepareState*,2> channels;
    BoundPreworkState& prework;
    FinishState& finish;
};
struct WideGraphServices {
    const init::BasePrepareHooks& base;
    const init::ChannelPrepareMath& channelMath;
    const prep::FilterDispatch& prepareDispatch;
    const prep::FilterMath& prepareMath;
    const prep::FilterDispatch& updateDispatch;
    const init::FilterUpdateMath& updateMath;
    const FinishProviders& finish;
};
enum class WideGraphStatus : std::uint8_t {complete,unsupported};
struct WideGraphResult {
    WideGraphStatus status;
    // Engaged only after a supported Base return. Source0/1, not enum bits.
    std::optional<std::uint64_t> sourceReturnBits;
};

// Compose the four former wide hook boundaries with the actual OWN Base,
// Channel, BoundPrework and Finish implementations. A single PrepareConfig
// object passes directly through Base/Wide. No temporary Fs mirror exists.
//
// Checks the demonstrated semantic identities BEFORE any call: the twelve
// requested slots; both filter views/pairs; Base.mode==Finish.flagA; six bank
// IDs/order; and each channel's two IR owners plus raw affine/phase/stereo
// requested slots in its three banks. The pan cache and range/skew metadata
// remain their distinct explicit owners, not guessed record aliases.
//
// Caller supplies one coherent initialized accessible graph with disjoint
// mutable owners except the explicit shared references. Binding/view/table/
// service identities stay stable; the existing Base hook may change its
// documented ranges. Normal OWN callbacks may mutate their admitted live
// fields, including requested slots at the observed times. Individual helper
// admissions and context/lifetime/FP domain rules still apply. These checks
// are not a global VM, native-instance, allocation or lifetime proof.
//
// Base's three support effects and Finish's external effects are explicit
// provider contracts. This does not supply their native implementations or
// native cold/public binding. A later unsupported result retains completed
// calls/writes; latch it. No rollback, retry, defaults or Source ABI casts.
WideGraphResult prepareWideGraph(const WideGraphState&,prep::PrepareConfig&,
                                 const WideGraphServices&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
