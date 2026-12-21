#pragma once
#include "RecoveredCompMono.hpp"
namespace reloaded::oracle::comp_reference {
struct Event {std::uint32_t block=0,id=0;float value=0.f;};
struct AutomationCase {
    reloaded::dsp::compressor::CompMonoState state;
    std::array<float,32> samples;
    std::array<Event,16> events;
    std::uint32_t blocks=0,eventCount=0;
};
}
