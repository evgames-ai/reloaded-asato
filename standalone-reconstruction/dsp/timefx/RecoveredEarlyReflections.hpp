#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::timefx {

inline constexpr std::size_t earlyBlockSize = 32;
inline constexpr std::size_t earlyRingSize = 16384;
inline constexpr std::size_t earlyTapCount = 16;

// These layouts deliberately retain the observed object's otherwise unused
// bytes, so a numerical reference can compare its entire mutable state.
struct Smoother20 {
    float sampleRate, smoothingMilliseconds, current, target, remainingSamples;
};

struct CrossfadePredelay {
    float sampleRate;
    std::uint32_t writeIndex;
    std::uint8_t pending;
    std::array<std::uint8_t, 3> padding;
    std::uint32_t activeHead;
    std::array<std::uint32_t, 2> delay;
    std::array<Smoother20, 2> gains;
    std::array<float, earlyRingSize> ring;
};

struct StereoTap16 {
    std::array<float, earlyTapCount> gainLeft, gainRight;
    std::array<std::uint32_t, earlyTapCount> readLeft;
    std::uint32_t writeLeft;
    std::array<float, earlyRingSize> ringLeft;
    std::array<std::uint32_t, earlyTapCount> readRight;
    std::uint32_t writeRight;
    std::array<float, earlyRingSize> ringRight;
};

struct EarlyTapTables {
    std::array<float, earlyTapCount> timesLeft, timesRight;
    std::array<float, earlyTapCount> gainsLeft, gainsRight;
    std::array<float, earlyTapCount> shapedGainsLeft, shapedGainsRight;
    std::array<float, earlyTapCount> gainsCopyLeft, gainsCopyRight;
};

struct EarlyReflectionsState {
    std::array<std::uint8_t, 0x80> opaquePrefix;
    float sampleRate, tapScale;
    CrossfadePredelay predelay;
    StereoTap16 taps;
    std::array<float, earlyBlockSize> monoScratch;
    EarlyTapTables tables;
    std::array<float, earlyBlockSize> leftScratch, rightScratch;
};

static_assert(sizeof(Smoother20) == 20);
static_assert(offsetof(CrossfadePredelay, ring) == 0x40);
static_assert(sizeof(CrossfadePredelay) == 0x10040);
static_assert(offsetof(StereoTap16, writeLeft) == 0xc0);
static_assert(offsetof(StereoTap16, ringLeft) == 0xc4);
static_assert(offsetof(StereoTap16, readRight) == 0x100c4);
static_assert(offsetof(StereoTap16, writeRight) == 0x10104);
static_assert(offsetof(StereoTap16, ringRight) == 0x10108);
static_assert(sizeof(StereoTap16) == 0x20108);
static_assert(offsetof(EarlyReflectionsState, predelay) == 0x88);
static_assert(offsetof(EarlyReflectionsState, taps) == 0x100c8);
static_assert(offsetof(EarlyReflectionsState, monoScratch) == 0x301d0);
static_assert(offsetof(EarlyReflectionsState, leftScratch) == 0x30450);
static_assert(offsetof(EarlyReflectionsState, rightScratch) == 0x304d0);
static_assert(sizeof(EarlyReflectionsState) == 0x30550);

// Observed prepare entry 0x142180490 (receives subobject +0x80), including
// original tables, tap buffer clear and predelay prepare 0x140625ae0.
// Preserves predelay history/write index and smoother durations, as source.
// Returns false without mutation outside the reviewed finite 8..96 kHz,
// 0..1000 ms domain. This is not the complete parent Reverb constructor.
bool prepareEarlyReflections(EarlyReflectionsState&, float sampleRate,
                             float predelayMilliseconds) noexcept;

// Native convenience for a fresh instance: clears state, establishes the
// supplied smoother duration, then calls the recovered prepare routine. The
// default 100 ms is observed in predelay constructor 0x140625b70.
// This zeroing wrapper is not presented as original constructor equivalence.
bool resetEarlyReflections(EarlyReflectionsState&, float sampleRate,
                           float predelayMilliseconds,
                           float smoothingMilliseconds = 100.0f) noexcept;

// Recovered parameter callback 0x14058bae0 and setter 0x140625a80.
// Schedules the inactive head, fades the active head toward zero, then lets
// processPredelayBlock32 complete the handoff. Repeated pending updates only
// replace the inactive head's delay. Same reviewed rate/time domain as prepare.
bool setEarlyPredelayMilliseconds(EarlyReflectionsState&, float milliseconds) noexcept;

// Source VA 0x1406251b0: two delayed heads, 32-sample smoothers and an
// observed pending-head transition. Reads both heads before writing input.
// writeIndex < 16384; activeHead < 2; samples/state must be disjoint.
void processPredelayBlock32(float* samples, CrossfadePredelay&) noexcept;

// Source VA 0x140624820. Source ring indices permit the sentinel 16384;
// an index that reaches exactly the end stays there until the next call.
// All indices <= 16384; input/output/state must be mutually disjoint.
void processStereoTap16Block32(float* left, float* right, const float* mono,
                               StereoTap16&) noexcept;

// Full observed early-reflections processing entry 0x14058bb30, called by
// the Reverb entry at subobject +0x61ea0. This is the real early stage only:
// late-reverb network, tone filters, global mix and bypass are separate.
// Exactly 32 samples per channel. Compile without fast-math/FMA contraction.
void processEarlyReflectionsBlock32(float* left, float* right,
                                    EarlyReflectionsState&) noexcept;

} // namespace reloaded::dsp::timefx
