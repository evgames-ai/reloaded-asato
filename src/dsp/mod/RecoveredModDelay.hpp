#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::mod {
// Arithmetic state of the real Chorus/Vibrato delay leaf14062b0c0.
// The caller owns ring storage and supplies the coefficient table generated
// by the surrounding native algorithm. This is not a generic replacement FX.
struct ModDelayState {
    std::array<float,6> coefficients{{1.f,0.f,0.f,1.f,0.f,0.f}};
    float feedback=0.f;
    std::array<float,8> history{};
    std::array<std::uint32_t,4> capacities{{1024,0,0,0}},cursors{};
};
// Exactly32 samples. Audio, signedReadControls and ring must be disjoint.
// Ring has capacities[0] floats, that capacity is a positive power of two,
// cursor0<capacity0. Controls are finite and safely convertible to int32.
// Like the original, decrements every signed control by1 IN PLACE, retains
// histories4..7, and advances ALL FOUR cursors by32 using their own masks.
void processModDelayBlock32(float* audio,float* signedReadControls,
    float* ring,ModDelayState&) noexcept;
}
