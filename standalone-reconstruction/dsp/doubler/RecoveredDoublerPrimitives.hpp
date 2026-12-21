#pragma once
#include "DoublerArithmeticProfile.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::doubler {
// Literal source layouts. Bytes marked opaque remain untouched by processing.
struct DoublerRandomState {
    std::array<std::uint8_t,256> permutation;
    std::uint32_t i,j;
};
static_assert(sizeof(DoublerRandomState)==0x108);
struct DoublerRandomRange {
    float lower,upper;
    DoublerRandomState random;
    std::uint32_t opaque110;
};
static_assert(sizeof(DoublerRandomRange)==0x114);
void initialiseDoublerRandom(DoublerRandomRange&) noexcept;
std::uint32_t nextDoublerRandom(DoublerRandomState&) noexcept;
float nextDoublerRandom(DoublerRandomRange&) noexcept;

struct DoublerAllpassState {
    std::array<std::uint8_t,4> flags;
    float first,second,third;
};
struct DoublerBandEnergyState {
    std::array<std::uint8_t,4> flags;
    float first,second,b0First,b0Second,a1First,a1Second;
};
struct DoublerDetectorState {
    std::int32_t cooldown;
    float threshold,power,attackCoefficient,releaseCoefficient;
    std::array<DoublerAllpassState,6> splitters;
    std::array<DoublerBandEnergyState,7> bands;
};
static_assert(sizeof(DoublerAllpassState)==16);
static_assert(sizeof(DoublerBandEnergyState)==28);
static_assert(offsetof(DoublerDetectorState,splitters)==0x14);
static_assert(offsetof(DoublerDetectorState,bands)==0x74);
static_assert(sizeof(DoublerDetectorState)==0x138);
void initialiseDoublerDetector(DoublerDetectorState&) noexcept;
void resetDoublerDetector(DoublerDetectorState&) noexcept;
bool processDoublerDetectorBlock32(DoublerDetectorState&,const float*) noexcept;

struct DoublerAdaptiveDelay {
    float* samples;
    std::int8_t* crossingOffsets;
    std::int32_t* periods;
    std::int32_t lastBlock;
    std::int8_t carriedBlock;
    std::array<std::uint8_t,3> opaque1d;
    float previousSample;
    std::int32_t writeIndex,periodCounter;
    float sampleRate,samplesPerMillisecond,millisecondsPerSample,maximumMilliseconds;
    float activeMilliseconds,targetMilliseconds;
    std::int32_t delaySamples,previousDelaySamples;
    float randomMilliseconds;
    std::uint8_t fading;
    std::array<std::uint8_t,3> opaque51;
    float fadeSeconds;
    std::int32_t fadeLength,fadePosition;
    float fadeReciprocal;
    std::int8_t blockIndex;
    std::array<std::uint8_t,3> opaque65;
    std::int32_t searchWidth;
    float historyThreshold,acceptanceSpan,opaque74;
    std::int32_t previousCandidate,searchAnchor;
};
static_assert(offsetof(DoublerAdaptiveDelay,writeIndex)==0x24);
static_assert(offsetof(DoublerAdaptiveDelay,fadePosition)==0x5c);
static_assert(sizeof(DoublerAdaptiveDelay)==0x80);
// All rings have exactly 3200 floats; metadata has 100 entries. The writer
// accepts blocks at indices 0,32,...,3168 and does not advance the write index.
void writeDoublerAdaptiveBlock32(DoublerAdaptiveDelay&,const float*) noexcept;
std::int32_t selectDoublerReferencePeriod(DoublerAdaptiveDelay&,std::int32_t& period) noexcept;
std::int32_t matchDoublerPeriod(DoublerAdaptiveDelay&,std::int32_t period,
    std::int32_t offset,float lowerMilliseconds,float upperMilliseconds) noexcept;
void readDoublerAdaptiveBlock32(DoublerAdaptiveDelay&,float*,DoublerArithmeticProfile = DoublerArithmeticProfile::windowsPe) noexcept;
} // namespace reloaded::dsp::doubler
