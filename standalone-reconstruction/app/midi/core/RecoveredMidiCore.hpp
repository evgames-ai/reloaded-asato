#pragma once
#include <cstddef>
#include <cstdint>

namespace reloaded::midi {

enum class RouteType:std::uint32_t {
    none=0,
    ccAbsolute=1,ccRelative=2,ccToggle=3,ccDecInc=4,ccGate=5,ccValue=6,
    ccPreset=7,ccPresetIncrement=8,ccAction=9,
    noteToggle=10,noteDecInc=11,noteGate=12,noteValue=13,notePreset=14,
    notePresetIncrement=15,noteAction=16,
    pcToggle=17,pcDecInc=18,pcValue=19,pcPreset=20,pcPresetIncrement=21,pcAction=22
};

// Numeric projection of native Routing (24 bytes). target holds an index/key,
// never a pointer: parameter index in low32, preset key64, action ID in low32.
struct Route {
    RouteType type=RouteType::none;
    std::uint8_t enabled=1,channel=0,data1=0,data2=0;
    float value=0.f;
    std::int32_t increment=0;
    std::uint64_t target=0;
};
static_assert(sizeof(Route)==24);
static_assert(offsetof(Route,target)==16);

struct Routing {
    std::uint32_t id=0,reserved=0;
    Route route;
};
static_assert(sizeof(Routing)==32);

enum class CommandType:std::uint32_t {
    setNormalizedValue=0,increment=1,toggle=2,preset=3,presetIncrement=4,action=5
};
struct Command {
    CommandType type=CommandType::setNormalizedValue;
    std::uint32_t reserved=0;
    std::uint64_t target=0;
    float value=0.f;
    std::int32_t increment=0;
};
static_assert(sizeof(Command)==24);

struct DispatchOptions {
    // Observed constructor defaults: Router+40=1, LearnState+59=1.
    std::uint8_t ccThreshold=1;
    bool continueAfterHandled=true;
    // Supply the result of the separate learner for THIS message. Merely
    // being in learn mode does not imply consumption in the original router.
    bool learnedMessage=false;
};
struct DispatchResult {
    bool handled=false;
    std::size_t matchedRoutes=0,commandCount=0;
};
using CommandSink=void(*)(void* context,const Command&) noexcept;

// Original14212ac60 and its CC/note/PC handlers. Preserves reverse routing
// order, exact channel matching, byte values and handled-without-command cases.
// Storage order is insertion order. Input is a complete raw packet, including
// status; NoteOn velocity0 remains distinguishable from a converted note enum.
// Callback and routes must remain valid for the call; no allocation or clock.
// Mapping normalized values/increments/toggles to model/native units and
// applying presets/actions belong to the host. The original returns handled
// independently of whether a listener ultimately accepts a command.
DispatchResult dispatchMidiMessage(const Routing* routes,std::size_t routeCount,
    const std::uint8_t* bytes,std::size_t byteCount,const DispatchOptions&,
    CommandSink sink=nullptr,void* context=nullptr) noexcept;

} // namespace reloaded::midi
