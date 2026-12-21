#pragma once
#include "RecoveredRoomFDN.hpp"
#include "RecoveredRoomPrepare.hpp"

namespace reloaded::dsp::cab {
struct RoomNetworkState {
    RoomFDNState fdn;
    timefx::CrossfadePredelay predelay;
    timefx::StereoTap16 early;
    std::array<RoomAllpassState,4> diffusers;
    float earlyGain=.5f,lateGain=.5f,diffusion=.5f,earlyFeedback=.5f;
    std::array<float,32> mono,diffused,earlyLeft,earlyRight,excitation;
    std::array<float,16> timesLeft,timesRight,gainsLeft,gainsRight;
};
static_assert(offsetof(RoomNetworkState,predelay)==0x120c04);
static_assert(offsetof(RoomNetworkState,early)==0x130c44);
static_assert(offsetof(RoomNetworkState,diffusers)==0x150d4c);
static_assert(offsetof(RoomNetworkState,earlyGain)==0x151d7c);
static_assert(offsetof(RoomNetworkState,mono)==0x151d8c);
static_assert(offsetof(RoomNetworkState,timesLeft)==0x15200c);
static_assert(sizeof(RoomNetworkState)==0x15210c);
struct RoomNetworkParameters {
    RoomFDNParameters fdn;
    float predelayMilliseconds=50.f,diffusion=.5f,earlyFeedback=0.f;
};
// Native fresh-state owner establishes original literal tables/coefficient
// defaults; prepare ports the network portion of60d9a0 and retains mix gains.
void initializeRoomNetwork(RoomNetworkState&) noexcept;
bool prepareRoomNetwork(RoomNetworkState&,const RoomNetworkParameters&) noexcept;
// Actual Room entry62b860. Explicit prepared state only.32samples per channel.
// Parent Room on/off, input levels/pans/EQ, cab sends and preparation separate.
void processRoomNetworkBlock32(const float* inputLeft,const float* inputRight,
                               float* left,float* right,RoomNetworkState&) noexcept;
} // namespace reloaded::dsp::cab
