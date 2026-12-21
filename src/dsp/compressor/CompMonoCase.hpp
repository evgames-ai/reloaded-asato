#pragma once
#include "RecoveredCompMono.hpp"
namespace reloaded::oracle::comp_reference {
struct Case {
    reloaded::dsp::compressor::CompMonoState state;
    std::array<float,32> samples;
    std::uint32_t blocks=1,requestAt=0xffffffffu,requestAgainAt=0xffffffffu;
    float requestedBypass=0.f;
    std::uint32_t eqRequestAt=0xffffffffu,eqRequestedBypass=0;
};
}
