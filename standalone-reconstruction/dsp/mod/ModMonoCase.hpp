#pragma once
#include "RecoveredModMono.hpp"
namespace reloaded::dsp::mod::reference {
struct MonoCase {
    ModMonoState state;std::array<float,32> samples;
    std::uint32_t blocks,modeAt,modeAgainAt,bypassAt,bypassAgainAt;
    float mode,bypass;
};
}
