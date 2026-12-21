#pragma once
#include "../mac_host_defaults_v1/Defaults.hpp"
#include "../mac_host_prepare_v1/Prepare.hpp"
#include "../mac_main_v1/Main.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_host_processing_v1 {
namespace hc=::reloaded::dsp::experimental::mac_host_control_v1;
namespace mn=::reloaded::dsp::experimental::mac_main_v1;
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;

// The stable caller-owned pointer ARRAY is live: callbacks may update its
// two pointer values. The reference identity/array lifetime remain stable.
// Each reached pointer must address32 accessible aligned floats. No prescale
// operand, scale default, SDK128 split or Source pointer/layout is represented.
struct Frame32 {std::array<float*,2>& channels;};
struct RouteState {
    const mn::MainState& main;
    hc::HostTargetState& host;
    std::uint8_t& dirty;                 // I7c=H14, distinct from host.flag12.
    const std::uint32_t& inputCount;     // I80, fresh at each reached phase.
    const std::uint32_t& outputCount;    // I84, not read for the early predicate.
    const std::uint64_t& savedResource;  // SAME Finish/config slot0; presence only.
};
struct RouteWork {
    // Same owner/view/backing configured by DirectPreparation. Full retained
    // allocations are checked, even after a logical shrink/reset. No second
    // saved block, cached channel pointers or nested-array object cast.
    const ::reloaded::dsp::experimental::mac_host_prepare_v1::OwnedHostBuffers& saved;
    mn::MainWork& main; // Existing Main scratch, never an active-state clone.
};
enum class RouteStatus : std::uint8_t {completeMain,completeSkip,unsupported};
enum class RouteStage : std::uint8_t {
    structure,ordinaryPrework,hostTargets,savedInput,decision,bypass,
    inputClocks,main,outputClocks,savedMix,complete
};
struct RouteResult {RouteStatus status;RouteStage stage;};

// Local32-sample OWN composition AFTER the unread outer prescale:
// ordinary BoundPrework(force0) -> acquire dirty/conditional release-clear
// and actual default host targets(force0) -> direct raw saved-input copy ->
// ordered first-output-clock/mode/acquire-host.flag12 predicate -> when Main
// is selected: distinct default G0(integer result ignored), fresh pointers/
// count, input clocks and actual Main -> common output clocks -> saved FMADD.
// The same host.flag12 IS I7a; no bypass mirror or G0-as-bypass fallback.
//
// Supports both Main and callback-free skip. Non-null resource and a reached
// bypass handshake return unsupported in place, retaining preceding effects.
// Only inputCount/outputCount==2 at their REACHED checks are admitted. Counts
// are not read during structure admission. Ranges must initially contain at
// least2records each; target updates still visit their entire actual ranges.
// The live host.ranges array MUST be exactly main.graph.base.records.
//
// Valid initialized OWN graphs, stable bindings/record/range-array identities,
// normal callbacks with declared permissions, qualified ARM64 RN/noFZ and
// disjoint whole storage are caller premises. Ordinary callbacks may change
// admitted live numeric/control/resource/count values and Frame32 pointer
// values, preserving pointer-array identity and valid ownership on return.
// Contexts must not corrupt views/tables, route/work/admin objects or lifetime.
// No asynchronous mutation/reentry, VM/global context proof or FP-status/errno
// equivalence is provided. Local address checks reject declared overlaps and
// owner mismatches before mutation and recheck fresh reached frame pointers.
// Numeric admission is staged by existing callees and reached comparisons;
// unused targets/time/N/Fs/inactive IR numeric data are never eagerly scanned.
//
// Unsupported is a caller latch. Prework/dirty/earlier record/audio/Main/work
// effects survive later failures. Main preserves audio only relative to its
// own entry, after input clocks may already have changed caller samples.
// No rollback, retry, prepare/reset, hidden provider, new smoother or gain/
// phase/delay correction is introduced. This is not a complete native wrapper,
// current receiver/cold/public/SDK/renderer or full25 fidelity admission.
RouteResult processPostPrescaleDirect32(const RouteState&,Frame32&,RouteWork&) noexcept;
} // namespace reloaded::dsp::experimental::mac_host_processing_v1
