#pragma once
#include "RecoveredModChorus.hpp"
namespace reloaded::dsp::mod::reference {
struct Case {ModChorusState state;std::array<float,32> samples;std::uint32_t blocks;};
}
