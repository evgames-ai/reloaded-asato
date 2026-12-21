#pragma once
#include <cstdint>
namespace reloaded::dsp::metronome {
struct MetronomeSampleView{const std::int16_t* samples=nullptr;std::uint32_t frames=0;};
// Real6042f0 PCM16 bank, all files48000Hz. Voice0 accent,1 regular,2 extra.
// Invalid indices return an empty view; the public control API validates them.
MetronomeSampleView metronomeSample(unsigned soundset,unsigned voice)noexcept;
}
