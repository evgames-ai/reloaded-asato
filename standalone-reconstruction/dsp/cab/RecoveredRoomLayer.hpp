#pragma once
#include "RecoveredRoomNetwork.hpp"
#include "../RecoveredFilterCoefficients.hpp"

namespace reloaded::dsp::cab {
struct RoomLayerState {
    RoomNetworkState network;
    std::array<GainState,2> dryPan{{{0.f,0.f,0.f},{0.f,0.f,0.f}}};
    std::array<GainState,2> wetInput{{{0.f,0.f,0.f},{0.f,0.f,0.f}}};
    std::array<RecoveredFilterState,2> firstFilter,secondFilter;
    GainState firstOutput,secondOutput;
    GainState dryMaster,wetMaster{0.f,0.f,0.f};
    GainTiming inputTiming{48000.f,10.f},bypassTiming{48000.f,50.f};
    std::uint32_t requested=0,current=0,pending=0,previousActive=0;
    std::uint32_t delay=0,delayedBranch=0,writeIndex=0;
    std::array<std::array<float,128>,2> alignment;
};
// Memory/reset portion62b7b0: preserves ring heads except modulated writes,
// clears histories and snaps the8feedback gains to recorded targets.
void resetRoomNetworkHistories(RoomNetworkState&) noexcept;
// Transition portion60c9f0; generic parameter scheduler and send gains separate.
void requestRoomLayerActive(RoomLayerState&,bool) noexcept;
// Full process60d3b0 with explicit state, including zero/nonzero alignment,
// filters, input levels/pan, Room transition and output mixing. Exactly32.
void processRoomLayerBlock32(float* left,float* right,RoomLayerState&) noexcept;
} // namespace reloaded::dsp::cab
