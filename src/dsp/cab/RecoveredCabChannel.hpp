#pragma once
#include "RecoveredCabMic.hpp"

namespace reloaded::dsp::cab {
struct CabinetChannelState {
    std::array<MicDSPState,3> cabinets;
    std::array<GainState,3> cabinetGain{{{1.f,1.f,0.f},{0.f,0.f,0.f},{0.f,0.f,0.f}}};
    GainTiming selectionTiming{48000.f,50.f};
    std::uint32_t currentCabinet=0,requestedCabinet=0,transitionPending=0;
};
// Exact stock zero-latency path of613380 and transition callbacks613af0/de0.
// Only currentCabinet convolves; other slots retain their state. Cab selection
// fades out, changes the selected processor, then fades in, as in the source.
void setCabinetChannelSelection(CabinetChannelState&,unsigned cabinet) noexcept;
void processCabinetChannelBlock32(float* left,float* right,CabinetChannelState&) noexcept;
} // namespace reloaded::dsp::cab
