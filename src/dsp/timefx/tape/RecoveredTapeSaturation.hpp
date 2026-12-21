#pragma once
#include "RecoveredTapePrimitives.hpp"
#include "RecoveredTapeSaturationNetwork.hpp"

namespace reloaded::dsp::timefx::tape {
struct TapeSaturationFollower {
    float rate,envelope,attackMilliseconds,releaseMilliseconds;
    float attackCoefficient,releaseCoefficient,last;
};
struct TapeSaturationState {
    std::array<std::uint8_t,0xc0> parameters;
    std::uint32_t opaqueC0;
    float inputGain,outputGain;
    TapeSaturationFollower follower;
    std::array<std::uint8_t,0x40> followerController;
    std::array<float,6> dcFilter;
    SourceGain20 wet,dry;
    std::uint32_t startupBlocks,padding16c;
    std::array<float*,3> arenaVector;
    std::uint64_t opaque188;
    std::array<float*,10> weights;
    float* biases;
    std::array<float*,3> states;
    float drive,smoothing,previousDrive;
    std::uint32_t dirty;
    float dcTarget,dcCurrent;
};
static_assert(sizeof(TapeSaturationState)==0x218);
static_assert(offsetof(TapeSaturationState,dcFilter)==0x128);
static_assert(offsetof(TapeSaturationState,wet)==0x140);
static_assert(offsetof(TapeSaturationState,weights)==0x190);
static_assert(offsetof(TapeSaturationState,drive)==0x200);

void bindTapeSaturationStorage(TapeSaturationState&,TapeSaturationArena&) noexcept;
void resetTapeSaturation(TapeSaturationState&,TapeSaturationArena&,
    float sampleRate=48000.0f,float drive=5.0f) noexcept;
// Native callback6192e0 expects [0,1], then multiplies it by ten. It changes
// conditioning input/DC target; it does not reset recurrent history.
bool setTapeSaturationDrive(TapeSaturationState&,float normalized) noexcept;
bool setTapeSaturationInputDb(TapeSaturationState&,float decibels) noexcept;
bool setTapeSaturationOutputDb(TapeSaturationState&,float decibels) noexcept;
void setTapeSaturationFollowerTimes(TapeSaturationFollower&,float attackMs,float releaseMs) noexcept;
void processTapeSaturationBlock32(float*,TapeSaturationState&,TapeSaturationArena&) noexcept;
}
