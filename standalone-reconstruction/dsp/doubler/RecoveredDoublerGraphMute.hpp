#pragma once
#include "RecoveredDoubler.hpp"

namespace reloaded::dsp::doubler {
inline constexpr float doublerGraphMuteSeconds=0.01f;
struct DoublerGraphGain32 {
    float current,target,step,lower,upper,seconds,length,sampleRate;
};
static_assert(sizeof(DoublerGraphGain32)==32);
void setDoublerGraphGainTarget(DoublerGraphGain32&,float) noexcept;
void prepareDoublerGraphGain(DoublerGraphGain32&,float sampleRate,float value,
                            float seconds=doublerGraphMuteSeconds) noexcept;
void renderDoublerGraphGainBlock32(float* gains,DoublerGraphGain32&) noexcept;
void applyDoublerGraphGainBlock32(float*,DoublerGraphGain32&) noexcept;
void applyDoublerGraphStereoBlock32(float*,float*,std::array<DoublerGraphGain32,2>&) noexcept;

struct DoublerGraphMuteState {
    std::array<DoublerGraphGain32,2> dry,wet,pre;
    bool muted=true,dirty=true;
    std::array<std::uint8_t,2> reserved{};
};
// The observed mode0/mix1 graph-mute branch. It is separate from node's
// internal enable and from the parallel stereo DoublerBypassGain processor.
void prepareDoublerGraphMute(DoublerGraphMuteState&,bool muted,
                            float sampleRate=48000.0f) noexcept;
void setDoublerGraphMuted(DoublerGraphMuteState&,bool muted) noexcept;
struct DoublerGraphMuteScratch {std::array<float,32> originalLeft,originalRight;};
bool beginDoublerGraphMuteBlock32(float*,float*,DoublerGraphMuteState&,DoublerGraphMuteScratch&) noexcept;
void finishDoublerGraphMuteBlock32(float*,float*,DoublerGraphMuteState&,const DoublerGraphMuteScratch&) noexcept;
// Input right carries the independent Gate sidechain. Does not consume the EQ
// right channel as dry audio. The caller keeps its parallel stereo dry branch.
// Mute affects pre-input and post-output ramps; full mute freezes audio state.
void processDoublerGraphMutedBlock32(float* monoThenLeft,float* sidechainThenRight,
    RecoveredDoubler&,DoublerGraphMuteState&) noexcept;
} // namespace reloaded::dsp::doubler
