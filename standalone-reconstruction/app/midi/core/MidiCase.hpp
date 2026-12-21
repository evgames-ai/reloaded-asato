#pragma once
#include "RecoveredMidiCore.hpp"
#include <array>
namespace reloaded::midi::reference {
inline constexpr std::size_t maximumRoutes=16;
struct Case {
    std::uint32_t routeCount=0,byteCount=0;
    std::uint8_t threshold=1,continueAfterHandled=1,nullBytes=0,reserved=0;
    std::uint32_t reserved2=0;
    std::array<Routing,maximumRoutes> routes{};
    std::array<std::uint8_t,8> bytes{};
};
static_assert(sizeof(Case)==536);
struct Output {
    std::uint32_t handled=0,matchedRoutes=0,commandCount=0,mutatedInputs=0;
    std::array<Command,maximumRoutes> commands{};
};
static_assert(sizeof(Output)==400);
inline void collect(void* context,const Command& command)noexcept{
    auto& output=*static_cast<Output*>(context);
    if(output.commandCount<maximumRoutes)output.commands[output.commandCount++]=command;
}
}
