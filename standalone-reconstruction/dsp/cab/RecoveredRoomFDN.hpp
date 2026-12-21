#pragma once
#include "RecoveredRoomPrimitives.hpp"
#include "../timefx/RecoveredEarlyReflections.hpp"
#include <cstddef>

namespace reloaded::dsp::cab {
struct RoomModulatedDelay {
    float sampleRate=48000.f,delayMilliseconds=10.f,minimumMilliseconds=2.f;
    std::uint32_t writeIndex=0;
    std::array<float,16384> ring;
};
// Explicit source layout62ce20. Not yet a complete prepared Room preset API.
struct RoomFDNState {
    std::array<std::uint32_t,6> read,write;
    std::array<float,262144> ring;
    std::array<RoomModulatedDelay,2> modulated;
    float sampleRate,modulationRate,phaseIncrement;
    std::array<float,2> phase,lastLFO;
    std::array<RoomDampingState,8> damping;
    float controlSampleRate,modulationDepth,controlMilliseconds,modulationSpread;
    std::uint32_t controlFlags;
    float dampingBlend;
    std::array<timefx::Smoother20,8> gains;
    std::array<float,8> gainTargets;
    std::array<float,8> delayMilliseconds,inputWeight,outputLeftWeight,outputRightWeight;
    std::array<std::array<float,8>,8> matrix;
    std::array<std::array<float,32>,8> tapped,feedback;
};
static_assert(offsetof(RoomFDNState,ring)==0x30);
static_assert(offsetof(RoomFDNState,modulated)==0x100030);
static_assert(offsetof(RoomFDNState,phaseIncrement)==0x120058);
static_assert(offsetof(RoomFDNState,damping)==0x12006c);
static_assert(offsetof(RoomFDNState,gains)==0x1201c4);
static_assert(offsetof(RoomFDNState,inputWeight)==0x1202a4);
static_assert(offsetof(RoomFDNState,matrix)==0x120304);
static_assert(offsetof(RoomFDNState,tapped)==0x120404);
static_assert(sizeof(RoomFDNState)==0x120c04);
// Source62ce20, qualified with explicit coefficients. Exactly32.
// Separate buffers and state; indices allow sentinel262144/16384; finite
// controls, phase in[0,2pi), bounded phaseIncrement and positive delays.
void processRoomFDNBlock32(const float* mono,float* left,float* right,RoomFDNState&) noexcept;
} // namespace reloaded::dsp::cab
