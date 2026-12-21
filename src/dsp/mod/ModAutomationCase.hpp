#pragma once
#include "RecoveredModMono.hpp"
namespace reloaded::dsp::mod::reference {
struct ModEvent {std::uint32_t block,id;float value;};
struct AutomationCase {ModMonoState state;std::array<float,32> samples;std::array<ModEvent,32>events;std::uint32_t eventCount,blocks;};
}
