#pragma once
#include "RecoveredTuner.hpp"
#include <array>
#include <cstdint>
namespace reloaded::dsp::tuner {
inline constexpr std::uint32_t tunerCorpusMagic=0x544e5231;
struct TunerCaseHeader {TunerState state;std::uint32_t blocks=0;};
struct TunerBlock {std::uint32_t count=8;TunerControls controls;std::array<float,32> audio{};};
}
