#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::timefx::tape {
// Exact 0x950-byte arena allocated by source saturation constructor619350.
// Includes weights, padding, two 16-float state banks and a 96-float scratch.
// Packed vector loads intentionally overlap adjacent groups of four neurons.
struct TapeSaturationArena { std::array<float,596> values{}; };
static_assert(sizeof(TapeSaturationArena)==0x950);
void loadRecoveredTapeSaturationWeights(TapeSaturationArena&) noexcept;
// Standalone transcription of complete 5301-byte arithmetic entry6207b0.
// Three input buffers correspond to the actual wrapper's duplicated input,
// a zero buffer, and its per-sample drive-conditioning values.
void processTapeSaturationNetworkBlock32(const float* input,const float* zero,
    const float* drive,float* output,TapeSaturationArena&) noexcept;
// Native interpolation61a600 resets both recurrent banks, preserving scratch.
void conditionTapeSaturationNetwork(TapeSaturationArena&,float drive,
    float& previousDrive,float& dcTarget,float& dcCurrent) noexcept;
}
