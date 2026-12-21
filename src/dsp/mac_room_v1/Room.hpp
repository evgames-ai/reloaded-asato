#pragma once
#include "../mac_cab_v1/PhysicalGain.hpp"
#include "Primitives.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_v1 {
using PhysicalGain = ::reloaded::dsp::experimental::mac_cab_v1::PhysicalGain;
inline constexpr unsigned roomBlockSize=32,roomTaps=8;
inline constexpr unsigned roomLargeRingSize=262144,roomModulatedRingSize=16384;
using RoomBlock=std::array<float,roomBlockSize>;
struct RoomStereoBlock {RoomBlock left,right;};

// Semantic owned storage, not Source layout. All members must be explicitly
// initialized by the caller's admitted prepared descriptor. No cold/default,
// constructor, public mapping, table producer or reset policy is inferred.
struct RoomModulatedDelay {
    float sampleRate,delayMilliseconds,minimumMilliseconds;
    std::int32_t writeIndex; // Normal admission includes the capacity sentinel.
    std::array<float,roomModulatedRingSize> ring;
};
struct RoomNetworkState {
    std::array<std::int32_t,6> readHeads,writeHeads;
    std::array<float,roomLargeRingSize> largeRing;
    std::array<RoomModulatedDelay,2> modulated;
    float phaseIncrement;
    std::array<float,2> phase,lastEndpoint;
    float depth,spread,dampingBlend;
    std::array<DampingState,roomTaps> damping;
    std::array<PhysicalGain,roomTaps> decay;
    std::array<float,roomTaps> inputWeights,outputLeft,outputRight;
    std::array<std::array<float,roomTaps>,roomTaps> matrix;
    std::array<DiffuserState,4> diffusers;
    float earlyScale,lateScale,diffusion,earlyFeedback;
    // Actual Main order: Source F2, then Source F1. Each pair has independent
    // L/R coefficients/states/scales and one shared stereo output-gain clock.
    std::array<BiquadPairState,2> filters;
};
struct RoomAlignmentState {
    std::array<float,128> left,right;
    std::uint32_t head,lag,branch; // branch0=dry scratch,1=wet scratch.
};
struct RoomState {
    RoomNetworkState network;
    RoomAlignmentState alignment;
    PhysicalGain dryLeft,dryRight,wetLeft,wetRight,dryMaster,wetMaster;
    std::uint32_t current,requested;
    std::uint8_t transitionFlag;
};
struct RoomWork {
    RoomStereoBlock dry,wet,output;
    RoomBlock mono,diffused,earlyLeft,earlyRight,excitation;
    std::array<RoomBlock,roomTaps> tapped,feedback;
    RoomBlock filtered,offsets;
};

// Narrow OWN provider boundaries for actual calls not qualified in the saved
// v87 Main packet. No extracted/Source pointer may be installed. Null is an
// explicit unsupported path, never a PE fallback or a silent bypass.
// predelay: in/out mono32, actual169eff0 at176699c.
// early: mutable mono32 input and both32-float outputs, actual169f734 at17669bc.
// Main reloads mono after this opaque call; input preservation is not assumed.
// wave: one finite float input/output, actual1ed43f4 after fmodf.
// Provider contexts may change only their owned helper state; they must not
// alias/mutate this RoomState, RoomWork outside the designated buffers, audio,
// function table or other coefficients. Early must write all64 output floats.
// Finite output and a true return are required. Failure may advance helper
// state; no purity, Source cold/binding or whole-graph rollback is implied.
struct RoomProviders {
    void* predelayContext=nullptr;
    bool (*predelay)(void*,RoomBlock&) noexcept=nullptr;
    void* earlyContext=nullptr;
    bool (*early)(void*,RoomBlock&,RoomBlock&,RoomBlock&) noexcept=nullptr;
    void* waveContext=nullptr;
    bool (*wave)(void*,float,float&) noexcept=nullptr;
};

// Core graph17668e4..1768784. Work.wet is the already input-gained stereo
// block; on success it contains the network+two-filter-pair output. State,
// Work and provider storage must be accessible, initialized and disjoint.
// Requires prepared finite coefficients/intermediates and qualified RN/FP
// environment, no concurrent mutation or unmodelled callback side effects.
// No allocation, prepare, table seed, live Source ABI or complete CAB claim.
// Missing providers or invalid indices return false; State/Work may already
// have advanced on later failures. Caller must latch the composing failure.
bool processRoomNetwork32(RoomNetworkState&,const RoomProviders&,RoomWork&) noexcept;

// Shell1766720..176892c for a selected32-frame send AFTER Main's selected-send
// gain. Creates dry/wet copies, advances the chosen128-ring before dispatch,
// uses explicit mode0/1 branches, then shared dry/wet clocks and FADD(wet,dry).
// Invalid current skips both mode bodies, as the saved local code does; an
// invalid alignment branch is an unsupported OWN path. No public enum claim.
// Final Main micA/micB/output masters/preserved dry add remain OUTSIDE this API.
// Input L/R spans and State/Work must be disjoint; exactly32 floats each.
// False leaves caller audio untouched but is NOT state/provider rollback.
bool processRoom32(float* left,float* right,RoomState&,
                   const RoomProviders&,RoomWork&) noexcept;

// Independently usable closed substeps for owned tests/composition.
bool advanceRoomAlignment32(RoomState&,RoomWork&) noexcept;
bool completeRoomSelection(RoomState&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_v1
