#pragma once
#include "RecoveredStockCab.hpp"
#include "RecoveredRoomLayer.hpp"

namespace reloaded::dsp::cab {
struct RoomSendParameters {bool active=false;float levelDecibels=-6.f;};
struct CabRoomParameters {StockCabParameters stock;std::array<RoomSendParameters,2> room;};
struct CabRoomState {
    StockCabState stock;
    RoomLayerState room;
    std::array<std::array<std::array<float,32>,3>,2> sends;
    GainState roomCabSwitch{0.f,0.f,0.f};
    GainTiming roomSwitchTiming{48000.f,50.f};
    std::uint32_t roomCabinet=0,switchBlocks=0;
    CabRoomParameters parameters;
    bool prepared=false;
};
// Complete stock cabinet/Room assembly in progress. Public Room controls are
// ActiveL/R and SendL/R only; MicType enums have no DSP mapping in source XML.
// Exactly48k/32frames, heap state. Custom IR and generic section wrapper separate.
bool prepareCabRoom48k(CabRoomState&,const CabRoomParameters&) noexcept;
bool setCabRoomParameters(CabRoomState&,const CabRoomParameters&) noexcept;
void processCabRoomBlock32(float* left,float* right,CabRoomState&) noexcept;
} // namespace reloaded::dsp::cab
