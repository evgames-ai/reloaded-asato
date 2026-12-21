#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::cab {
// Source62c2e0 state layout, embedded four times in Room62b860.
struct RoomAllpassState {
    float coefficient=0.f;
    std::uint32_t writeIndex=0,readIndex=0;
    std::array<float,256> ring{};
};
static_assert(sizeof(RoomAllpassState)==0x40c);
// Exactly32 samples, input/output disjoint or exactly aliased. Indices0..255.
void processRoomAllpassBlock32(const float* input,float* output,RoomAllpassState&) noexcept;
// Two cascaded first-order sections62ebc0 used by the8 FDN branches.
struct RoomDampingState {
    float sampleRate=48000.f,previousInput=0.f,previousOutput=0.f,previousIntermediate=0.f;
    float secondA1=0.f,secondB0=1.f,secondB1=0.f;
    float firstA1=0.f,firstB0=1.f,firstB1=0.f;
};
static_assert(sizeof(RoomDampingState)==40);
void processRoomDampingBlock32(float* samples,RoomDampingState&) noexcept;
} // namespace reloaded::dsp::cab
