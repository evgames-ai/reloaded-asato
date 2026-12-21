#pragma once
#include "Assets.hpp"
#include "Convolution.hpp"
#include "PhysicalGain.hpp"

namespace reloaded::dsp::experimental::mac_cab_v1 {
struct ScalarRecord {
    std::uint32_t mode=0;
    void (*callback)(void*,float) noexcept=nullptr;
    void* context=nullptr;
    float requested=0.f;
    bool dirty=false;
    std::uint32_t remaining=0;
    float increment=0.f,current=0.f;
    // OWN support channel, not a Source field/return or second callback.
    // Only consulted after this record's callback actually executes, using
    // the SAME context passed to that invocation. The captured binding and
    // its lifetime remain valid through the probe; the callback may rebind
    // record metadata for future visits without redirecting this probe.
    // The probe only observes its OWN latch.
    bool (*supportProbe)(const void*) noexcept=nullptr;
    // Semantic Source L30 duration N, distinct from the L34 live countdown.
    // Bank fanout setters consume it; traversal decrements only remaining.
    // OWN field order/size is not the native record ABI or a cold-state seed.
    std::uint32_t transitionSamples=0;
};
struct GridMorph {
    float targetPosition=0.f,targetDistance=0.f;
    float position=0.f,distance=0.f;
    float positionIncrement=0.f,distanceIncrement=0.f;
    std::uint64_t remaining=0;
};
struct CornerCache {const float* samples=nullptr; float weight=0.f;};
struct IRState {
    std::array<ScalarRecord,3> controls{};
    GridMorph grid{};
    int requestedMicrophone=0,currentMicrophone=0;
    bool micSwitchPending=false,dirty=false,custom=false;
    PhysicalGain loaderGain{};
    bool coefficientsReady=false,historyCleared=false;
    std::array<CornerCache,4> corners{};
    std::array<float,impulseLength> work{},customForward{};
    ConvolutionState fir{};
};
enum class UpdateResult {idle,updated,unsupported};

// Semantic transcription of selected-CF176c124 (bank0),176b950 (bank1),
//176b17c (bank2). Tables differ; the observed update operation graph is shared.
// Each record/callback is loaded after earlier callbacks return. Contexts must
// remain stable; callbacks obey the normal ABI and the declared FP environment.
// OWN admission: fixed3x6 grids, bank0..2,mic0..9,finite normalized axes and
// nonalias immutable stock cells. Overlapping stock/owner spans are explicitly
// unsupported, so the Source overlapping-scalar FMA path is not approximated.
// Null cells retain BOTH cached pointer and weight; an unusable active cache
// is unsupported. No whole-operation rollback: callbacks and earlier state
// writes can precede a later admission failure, as documented by the Source.
UpdateResult updateIR(IRState&,AssetView,unsigned bank,bool forceCallbacks=false) noexcept;
} // namespace reloaded::dsp::experimental::mac_cab_v1
