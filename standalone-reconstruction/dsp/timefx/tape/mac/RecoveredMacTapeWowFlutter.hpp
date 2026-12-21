#pragma once

// WRITTEN-ONLY common OWN supplied-value API. No numerical implementation.
// Literal ARM64 layout assertions below have NOT been compiled or executed.
// No native ABI, constructor, table identity, defaults, phase/rate or cold claim.
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::timefx::tape::mac::wowflutter {

using Block32 = std::array<float, 32>;

struct FilterHistory { float z1; float z2; };
struct WowState {
    float phase;
    std::int32_t tableIndex;
    std::uint32_t pointIndex;
    std::array<float, 4> points;
    std::array<FilterHistory, 3> histories;
};
struct FlutterState { float phase; std::int32_t tableIndex; };
struct ModelState { WowState wow; FlutterState flutter; };
struct Parameters {
    float wowLevel;
    float wowGain;
    float sharedIncrement;
    float flutterDepth;
    // Each row is b0,b1,b2,a1,a2. Only consumed on a wow wrap event.
    std::array<std::array<float, 5>, 3> coefficients;
};
struct ReadSpan { const float* data; std::size_t count; };
struct Inputs {
    ReadSpan wowTable;
    ReadSpan flutterTable;
    ReadSpan initialRing;
    Block32 audio;
    ModelState state;
    Parameters parameters;
    std::int32_t wowLength;
    std::int32_t flutterLength;
    std::uint32_t ringSize;
    std::uint32_t writeIndex;
};
struct RingWrite { std::uint32_t index; float value; };
struct Result {
    Block32 audio;
    ModelState state;
    std::array<RingWrite, 32> writes;
    std::uint32_t writeIndex;
};

// Inherit exact FPCR 0 or 0x01000000; no FP control writes or fallback.
// Exactly32 frames. Readonly input and all32 journal writes are logical OWN data.
// Stage the entire result; false must preserve EVERY byte of result unchanged.
// Result must be disjoint from Inputs and every live input pointee (caller
// premise). Active spans additionally have testable live/safe/range/overlap
// guards; readonly table-table overlap is permitted. No pointee alias claim is
// made for a deliberately invalid inactive descriptor. When no wow event occurs,
// do not validate/inspect wowTable, wowLength or wow tableIndex as arithmetic.
// Only visited table/ring values are checked finite. Unused raw history words
// (including NaN bits) survive. Exactly3 one-sample filters PER WOW EVENT.
bool process32(const Inputs& input, Result& result) noexcept;

static_assert(sizeof(float) == 4 && sizeof(void*) == 8 && sizeof(std::size_t) == 8);
static_assert(std::is_standard_layout_v<Inputs> && std::is_trivially_copyable_v<Inputs>);
static_assert(std::is_standard_layout_v<Result> && std::is_trivially_copyable_v<Result>);
static_assert(sizeof(FilterHistory) == 8);
static_assert(sizeof(WowState) == 52 && offsetof(WowState, points) == 12
              && offsetof(WowState, histories) == 28);
static_assert(sizeof(FlutterState) == 8 && sizeof(ModelState) == 60
              && offsetof(ModelState, flutter) == 52);
static_assert(sizeof(Parameters) == 76 && offsetof(Parameters, coefficients) == 16);
static_assert(sizeof(ReadSpan) == 16 && offsetof(ReadSpan, count) == 8);
static_assert(offsetof(Inputs, audio) == 48 && offsetof(Inputs, state) == 176
              && offsetof(Inputs, parameters) == 236 && offsetof(Inputs, wowLength) == 312
              && offsetof(Inputs, flutterLength) == 316 && offsetof(Inputs, ringSize) == 320
              && offsetof(Inputs, writeIndex) == 324 && sizeof(Inputs) == 328);
static_assert(sizeof(RingWrite) == 8 && offsetof(RingWrite, value) == 4);
static_assert(offsetof(Result, state) == 128 && offsetof(Result, writes) == 188
              && offsetof(Result, writeIndex) == 444 && sizeof(Result) == 448
              && alignof(Result) == 4);

} // namespace reloaded::dsp::timefx::tape::mac::wowflutter
