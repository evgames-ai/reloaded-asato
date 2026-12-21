#pragma once
#include "RecoveredCabFIR.hpp"
#include "../RecoveredGain.hpp"

namespace reloaded::dsp::cab {
struct MicDSPState {
    std::array<FIRState,2> convolution;
    std::array<GainState,2> loaderGain;
    GainState levelPhase;
    GainState panLeft,panRight;
    GainState rightInput{0.f,0.f,0.f};
    GainState leftToRight;
    GainTiming timing{48000.f,10.f};
    float levelAmplitude=1.f,phaseSign=1.f,pan=0.f;
    std::uint32_t stereo=0;
};
void setMicLevel(MicDSPState&,float decibels) noexcept;
void setMicPhase(MicDSPState&,bool inverted) noexcept;
void setMicPanAndStereo(MicDSPState&,float normalizedPan,bool stereo) noexcept;
// Selected-cab branch of613380: stereo input stage, two original FIR leaves,
// loader/level/phase gains, mono merge, room-send capture, then pan. Exactly32.
// IR taps and state must already be supplied. Disjoint left/right arrays.
void processMicBlock32(float* left,float* right,float* roomMono32,MicDSPState&) noexcept;
} // namespace reloaded::dsp::cab
