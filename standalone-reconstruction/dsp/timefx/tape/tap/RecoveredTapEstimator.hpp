#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::timefx::tape::tap {
// Fixed storage for the payload of original1421836e0. Unused array elements
// are retained across logical resets, as in the original reserved vectors.
struct TapEstimatorState {
    std::array<std::int64_t,8> timestamps;
    std::array<float,8> weights;
    std::uint64_t count=0;
    float intervalMilliseconds=0,variance=0;
};
static_assert(sizeof(TapEstimatorState)==112);
void resetTapEstimator(TapEstimatorState&) noexcept;
// A first tap, duplicate, backwards timestamp, delta<10 or delta>2000 starts
// a new history and returns-1. Valid later taps return the source estimate.
float tapIntervalAtMilliseconds(TapEstimatorState&,std::int64_t now) noexcept;
// Original1415fcfd8 exposes signed100ns ticks;1421836e0 truncates /10000.
float tapIntervalAt100ns(TapEstimatorState&,std::int64_t unixTicks) noexcept;

// Exact source fields388..3a8; pad and unknown398 are preserved. This is an
// independent callback result, not the GUI property's BPM producer.
struct TapeTapControllerState {
    std::uint8_t dirty=0;
    std::array<std::uint8_t,3> opaque389{};
    std::int32_t syncMode=0,note=13;
    float freeMilliseconds=500,opaque398=0,hostTempo=120,panelTempo=120,syncedMilliseconds=500;
};
static_assert(sizeof(TapeTapControllerState)==32);
void applyTapeTapInterval(TapeTapControllerState&,float interval) noexcept;
float tapTapeCallbackAtMilliseconds(TapEstimatorState&,TapeTapControllerState&,std::int64_t now) noexcept;

// Numeric parts observed in GUI getter141af66c0 and predicate141af7c90.
// GUI estimator equivalence is kept separate from the unprotected DSP entry.
bool guiTapHasEstimate(float intervalMilliseconds) noexcept;
float guiTapBeatsPerMinute(float intervalMilliseconds,float minimumBpm,float maximumBpm) noexcept;
} // namespace reloaded::dsp::timefx::tape::tap
