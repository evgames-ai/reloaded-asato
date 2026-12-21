#pragma once
#include "FDNPrepare.hpp"
#include "FilterPair.hpp"
#include "PrepareConfig.hpp"

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
// References to the actual twelve requested owners, not persistent value
// mirrors or a public parameter projection. Base and channel hooks run before
// the dry pair is read; the remaining ten inputs are snapshotted later.
// These live initialized owners must remain stable and mutually disjoint,
// and disjoint from prepared destinations/administrative storage. The checked
// composition binder proves only its local table/record shape, not this whole
// graph, accessibility, lifetime, or VM safety. OWN hooks may mutate requested
// fields before/after their read points while preserving reference identities.
struct WidePrepareControls {
    const float& dryScale; // X26+0; normalization/units are not inferred.
    const float& dryPan;   // +40.
    const float& predelay; // +480.
    const float& diffusion; // +4c0.
    const float& earlyFeedback; // +500.
    const float& decay; // +540.
    const float& firstValue; // +580.
    const float& firstGain; // +5c0.
    const float& secondValue; // +600.
    const float& secondGain; // +640.
    const float& phaseRate; // +680.
    const float& depth; // +6c0.
};
struct WidePrepareTables {
    std::array<float,16> timesLeft,timesRight,weightsLeft,weightsRight;
};
using WidePrepareConfig = PrepareConfig;

// A semantic view. No network, gain, filter, history or control alias is kept
// in duplicate storage. In particular FDN H+4/H+c/H+14 are already network
// depth/spread/dampingBlend. Filter views MUST refer to network.filters[0/1]
// in actual prepare call order F2 then F1. All references remain caller-owned.
struct WidePrepareState {
    ::reloaded::dsp::experimental::mac_room_v1::RoomState& room;
    FDNPrepareState& fdn;
    std::array<FilterPairPrepareState*,2> filtersInCallOrder;
    std::array<::reloaded::dsp::experimental::mac_room_v1::PhysicalGain,2>& flagGains;
    std::array<::reloaded::dsp::experimental::mac_room_v1::PhysicalGain,3>& postGains;
    ::reloaded::dsp::experimental::mac_room_v1::PhysicalGain& selectedSend;
    WidePrepareControls controls;
    WidePrepareTables earlyTables; // Explicit inputs; no96/64 producer/default.
    std::array<std::uint8_t,2> flags; // K+16f494/+495; no public names.
    std::array<float,2> cachedMainLevels; // K+16f498/+49c, both/one flag paths.
    float cachedDryPan,cachedDryScale; // Distinct source slots X26+80/+84.
    float predelaySourceFs; // Predelay S+0: process does not read this word.
    float modulationSourceFs,modulationSourceRate; // B+120050/+54.
};

// Only OWN callbacks/contexts may be installed. These are explicit unresolved
// composition premises, not Source/extracted addresses or recovered ABI.
// base may update its OWN context and the supplied view/config; the Fs load
// follows it and is retained as a float value across both channel hooks even
// if their OWN context changes the shared config. Channel hooks run0,1 and
// may update their context/view, including the live requested owners. prework
// represents actual1765e20(W1=1); finish represents unresolved5830..5888.
// No callback may rebind view references/pointers, mutate hook/dispatch/math
// tables or access Source/private data. Context storage must be live/disjoint
// from protected view/state/input tables (complete extents are caller premises).
// A noop test hook is synthetic and does not close native base/lifecycle proof.
struct WidePrepareHooks {
    void* context=nullptr;
    bool (*base)(void*,WidePrepareState&,WidePrepareConfig&) noexcept=nullptr;
    bool (*channel)(void*,unsigned,float,WidePrepareState&) noexcept=nullptr;
    bool (*prework)(void*,std::uint32_t,WidePrepareState&) noexcept=nullptr;
    bool (*finish)(void*,WidePrepareState&) noexcept=nullptr;
};

// Actual1774e50..17758bc numeric/call sequence, conditional on all OWN hooks
// returning normally with coherent prepared storage. The first two channel
// calls and unresolved base/final lifecycle remain those explicit hooks.
// No cold/default tables, public binding, global5ae6a54 or whole-CAB proof.
// ARM64 RN/qualified FP environment, finite used intermediates and admitted
// signed ring heads are required. Missing hooks reject before mutation.
// Later failure preserves neither state nor hook effects; latch false, no retry.
bool prepareWide(WidePrepareState&,WidePrepareConfig&,const WidePrepareHooks&,
                 const FilterDispatch&,const FilterMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
