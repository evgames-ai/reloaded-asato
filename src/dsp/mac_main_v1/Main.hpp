#pragma once
#include "../mac_room_composition_v1/WideGraph.hpp"
#include "../mac_room_v1/Helpers.hpp"
#include "../mac_room_v1/Wave.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace reloaded::dsp::experimental::mac_main_v1 {
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;
namespace rm=::reloaded::dsp::experimental::mac_room_v1;
namespace comp=::reloaded::dsp::experimental::mac_room_composition_v1;

// Actual buffer-selector fields L+154=C-4, NOT currentMicrophone L+134,
// Channel.current/requested or a positional constant0/1. Each pointed owner
// is live initialized int32 storage, separate from the semantic IRState.
// Shape: [two Channel owners][three banks][two sequential FIR calls].
using BufferSelectors=std::array<
    std::array<std::array<const std::int32_t*,2>,cab::channelBanks>,2>;
struct MainState {
    const comp::WideGraphState& graph;
    const std::uint32_t& liveSendSelector; // K+7cc, distinct from Channel state.
    std::uint32_t& cachedSendSelector;     // K+16f4b4.
    std::uint32_t& periodicCounter;        // K+16f4b8, wrapping uint32.
    BufferSelectors bufferSelectors;
};

// OWN scratch only, no active gain/IR/helper/network mirror or Source frame
// layout. A/B/Z begin as three independent copies BEFORE the first gain.
// output stages the Source final P writes so OWN false preserves caller audio.
struct MainWork {
    cab::ChannelStereoBlock a,b,z,send,output;
    std::array<cab::ChannelWork,2> channels;
    rm::RoomWork room;
    rm::PredelayWork predelay;
    rm::EarlyWork early;
};

// OWN composition admission only: the existing Main owner/storage equations,
// augmented with caller-supplied disjoint data spans. Inspects addresses and
// administrative identities, never audio/FP values or processing state. It
// performs no Main/prework/clock/prepare step. Additional spans must already
// have been formed from valid aligned OWN objects; all spans are exclusive.
// This is not Source validation or a VM/context/lifetime/concurrency proof.
bool admitMainStorage32(const float* left,const float* right,const MainState&,
                        const MainWork&,
                        std::span<const cab::AddressSpan> additional) noexcept;

// Closed1766554..17665ec local step, separately usable for OWN tests.
// First store uint32(counter+1), including wrap. If newCount>150: freshly
// copy liveSelector to cachedSelector, store selectedSend ms50, then compare
// old target to1. Only an epsilon-significant change stores target1 and
// schedules FRINTA(N/fmod32 choice) from N=FRINTM(RN32(Fs*float0.05)). This
// is ONE multiplication, never (Fs*.001)*50, and it does not reset counter.
// Otherwise select the existing cache without reading liveSelector or gain.
// Current is never snapped or otherwise written by this helper.
//
// Distinct aligned live counter/live/cache/gain/selected output spans required.
// Shape failure precedes mutation. Finite checks occur only for reached float
// operands/intermediates. A later OWN false retains counter/cache/ms/target
// stores already performed, but leaves the OWN selected output unchanged.
// This is not Source validation/return behavior or a runtime-binding proof.
// Uses actual platform fmodf under the retained static-import/conforming RN
// math premise. It invokes no Source/extracted address or arbitrary provider.
bool advancePeriodicSend(std::uint32_t& counter,const std::uint32_t& liveSelector,
                         std::uint32_t& cachedSelector,cab::PhysicalGain& selectedSend,
                         std::uint32_t& selected) noexcept;

// Actual INNER Main17663b4 normal prepared32-sample composition ONLY:
//   copy A/B/Z -> post[2](Z) -> flag[0](A) -> flag[1](B)
//   -> Channel0(A) -> Channel1(B) -> periodic send selector/clock
//   -> copy each selected persistent pre-pan send -> selectedSend gain
//   -> actual Room -> FADD(FADD(B,A),Room) -> post[0] -> post[1] -> FADD(+Z).
// Source selector1/2 chooses send bank1/2, all other raw values choose bank0.
// It need not equal either Channel.current. An unrendered selected bank uses
// its existing persistent roomSend; no send is regenerated or zeroed here.
//
// All six external gains and Room/Channel/helper/IR states are reached DIRECTLY
// through the SAME graph used by Wide preparation/ordinary BoundPrework.
// Local address equations validate the twelve requested slots, prepared filter
// pairs, Base-mode/Finish flag identity, two Channel owners, six banks/ids and
// twelve IR links. No private validator, prepare call, state clone or fallback
// replaces those owner identities. Only the active Channel bank's two signed
// selector/readiness values are read at its reached call; inactive IR views
// are unused, not a replacement FIR/default selector.
//
// Predelay/Early providers call actual processPredelay32/processEarly32 on
// graph.wide.fdn.predelay/early and this Work's helper scratch. Wave calls
// actual systemSine. They introduce no generic/noop/PE provider or helper-state
// copy. Their declared finite/index/nonalias/FP domains remain prerequisites.
//
// Accessible initialized exclusive OWN storage and qualified RN FP policy
// required. Caller L/R each32 floats, disjoint from each other/state/work.
// Active mutable owners, administrative views/tables and explicit selector
// owners have stable lifetimes/identities and declared disjoint storage except
// demonstrated shared references. Local span checks are not a VM/global graph
// lifetime or concurrency proof. Callbacks/imports obey their own contracts.
// Float admission is staged at the reached operation, never a whole Room/IR
// numeric scan. False latches unsupported, preserves caller audio, and retains
// all earlier state/work effects; no whole-state rollback or implicit retry.
//
// No ordinary prework is called inside this inner body. Outer global5ae6a54,
// I/O clocks/host hooks/bypass/SDK cadence, native cold/public/lifecycle and
// final full25 remain outside this boundary. No unity scale/default/noop is
// supplied for them; accepting this function does not qualify a whole product.
bool processMain32(float* left,float* right,const MainState&,MainWork&) noexcept;
} // namespace reloaded::dsp::experimental::mac_main_v1
