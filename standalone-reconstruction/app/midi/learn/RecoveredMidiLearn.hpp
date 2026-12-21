#pragma once
#include "../core/RecoveredMidiCore.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace reloaded::midi::learn {

enum class TargetKind:std::uint32_t {
    none=0,parameter=1,parameterValue=2,parameterKind3=3,
    parameterGate=4,parameterToggle=5,preset=6,presetIncrement=7,action=8
};
// Numeric source LearnTarget, 24 bytes. Parameter/action keys use low32;
// preset uses64. value is already normalized by the parameter layer.
struct LearnTarget {
    TargetKind kind=TargetKind::none;
    std::uint32_t reserved=0;
    std::uint64_t target=0;
    float value=-1.f;
    std::int32_t increment=0;
};
static_assert(sizeof(LearnTarget)==24);

struct LearnOptions {
    std::uint8_t ccThreshold=1;
    bool stopAfterLearning=true,allowMultipleBindings=true,keepExistingTargetBindings=false;
    // Convenience default for a48k host. Source constructor starts at0 and
    // its prepare setter stores double(float(hostSampleRate)).
    double unitsPerSecond=48000.;
};
struct Message {
    std::int64_t timestamp=0;
    std::array<std::uint8_t,3> bytes{};
    std::uint8_t size=0;
    std::uint32_t reserved=0;
};
static_assert(sizeof(Message)==16);
struct LearnState {
    // Inline state is copyable for snapshots/tests. Treat history/count/last
    // as observations: only these functions maintain their bounded invariants.
    LearnTarget target;
    LearnOptions options;
    std::array<Message,5> history{};
    std::uint32_t historyCount=0;
    bool active=false;
    std::array<std::uint8_t,3> reserved{};
    std::int64_t lastTimestamp=std::numeric_limits<std::int64_t>::min();
};

enum class RemovalKind:std::uint32_t {routingFilter=0,presetKey=1,actionId=2};
struct RemovalRule {
    RemovalKind kind=RemovalKind::routingFilter;
    std::uint32_t typeMask=0; // zero means all types; bit0 is reserved, not set.
    std::uint64_t target=0;
    std::int32_t parameter=-1; // native wildcard
    float value=-1.f;         // only filters value routes when within[0,1]
    std::int32_t increment=0; // zero means no preset-increment constraint
    std::uint8_t channel=255,number=255;
    std::array<std::uint8_t,2> reserved{};
};
struct LearnResult {
    bool complete=false,consumed=false;
    std::uint8_t removalCount=0,reserved=0;
    Route candidate;
    std::array<RemovalRule,6> removals{};
};

// Fresh numeric state; the convenience reset is host policy, not a claim that
// the commercial set-active setter clears history (it does not).
void resetMidiLearn(LearnState&,const LearnOptions& options={}) noexcept;
// Source target/active setters retain history. begin composes both setters.
// Target equality follows the source unordered float comparison: equal signed
// zeros or NaN in either value do not by themselves replace the context.
void setMidiLearnTarget(const LearnTarget&,LearnState&) noexcept;
void beginMidiLearn(const LearnTarget&,LearnState&) noexcept;
void setMidiLearnActive(bool active,LearnState&) noexcept;

// timestamp and unitsPerSecond must describe the same clock. The source host
// advances sample counters by audio-frame count; no OS/device clock is read.
// Applies the original router's status filter, then the learner. Only length2
// or3 is collected. Expiry is evaluated on incoming messages, not by a timer.
// Incomplete collection leaves consumed=false, so existing routes still run.
// Malformed length2 NoteOn uses a zero-padded third byte here. Original reads
// that byte before checking its length; parity for malformed short NoteOn is
// qualified only with readable zero padding (normal NoteOn is3bytes).
LearnResult processMidiLearn(const std::uint8_t* bytes,std::size_t byteCount,
    std::int64_t timestamp,LearnState&) noexcept;

// Host applies removals before appending candidate, outside route iteration.
// Allocation, new routing IDs, persistence and listener notification are host
// effects. This predicate carries the recovered numeric deletion criteria.
// It accepts a stored NaN value under a finite value filter, matching the
// original UCOMISS/JNE branch; floating-point exception flags are not modeled.
bool matchesLearnRemoval(const Routing&,const RemovalRule&) noexcept;

} // namespace reloaded::midi::learn
