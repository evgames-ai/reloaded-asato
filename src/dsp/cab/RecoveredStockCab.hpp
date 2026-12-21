#pragma once
#include "RecoveredCabChannel.hpp"
#include "RecoveredCabIR.hpp"

namespace reloaded::dsp::cab {
struct CabMixState {
    std::array<CabinetChannelState,2> microphones;
    std::array<GainState,2> activity;
    GainState normalization,wetMaster,dryMaster{0.f,0.f,0.f};
    GainTiming timing{48000.f,10.f};
    std::array<std::uint32_t,2> active{{1,1}};
    float bothScale=1.f,singleScale=1.f;
};
// Source611e70/611c00/6122e0. At least one active mic selects the wet path;
// both off selects original dry input. This is distinct from section bypass.
void setCabMicActive(CabMixState&,unsigned side,bool active) noexcept;
// Source610f20 stock stereo mix with the room contribution explicitly absent.
void processCabMixBlock32(float* left,float* right,CabMixState&) noexcept;

struct StockMicParameters {
    std::array<unsigned,3> microphone{{0,0,0}};
    float position=.5f,distance=0.f,levelDecibels=0.f,pan=0.f; // pan DSP range[-1,+1]
    bool active=true,inverted=false,stereo=false;
};
struct StockCabParameters {
    Cabinet cabinet=Cabinet::d30;
    std::array<StockMicParameters,2> mic;
    StockCabParameters()noexcept{mic[1].microphone={8,8,8};}
};
struct StockIRState {
    PositionState morph;
    unsigned microphone=0,requestedMicrophone=0;
    bool changePending=false,dirty=true;
};
struct StockCabState {
    CabMixState mix;
    std::array<std::array<std::array<StockIRState,2>,3>,2> impulses;
    StockCabParameters parameters;
    bool prepared=false;
};
// Native assembly of recovered stock leaves, with explicit48kHz boundary.
// Heap ownership recommended (~150KB). No allocation or file access in process.
// CustomIR index10 and room are unsupported and must be rejected by callers.
// The outer module's generic parameter smoothing / bypass wrapper is separate.
bool prepareStockCab48k(StockCabState&,const StockCabParameters&) noexcept;
bool setStockCabParameters(StockCabState&,const StockCabParameters&) noexcept;
void processStockCabBlock32(float* left,float* right,StockCabState&) noexcept;
} // namespace reloaded::dsp::cab
