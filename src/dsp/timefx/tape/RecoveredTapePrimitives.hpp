#pragma once
#include "RecoveredTapeModulation.hpp"
#include "../../RecoveredGain.hpp"
#include "../../RecoveredFilterCoefficients.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::timefx::tape {
struct SourceGain20 {
    float sampleRate=48000.0f,milliseconds=10.0f,current=0.0f,target=0.0f,remaining=0.0f;
};
static_assert(sizeof(SourceGain20)==20);
void applyTapeSourceGain32(float*,SourceGain20&) noexcept;
void setTapeSourceGainTarget(SourceGain20&,float) noexcept;
void snapTapeSourceGain(SourceGain20&) noexcept;

struct TapeGateState {
    float fastCoefficient,slowCoefficient,openingCoefficient,closingCoefficient;
    float fastPower,slowPower,envelope,thresholdPower;
};
static_assert(sizeof(TapeGateState)==32);
// Complete call-free processor 0x14061d0a0. The detector pointer and audio
// pointer may alias, as they do in the actual TapeDelay composition.
void processTapeGateBlock32(float* audio,const float* detector,TapeGateState&) noexcept;
void resetTapeGate(TapeGateState&,float thresholdDb=-80.0f) noexcept;
bool setTapeGateThresholdDb(TapeGateState&,float thresholdDb) noexcept;

struct TapeSourceBand {
    std::array<std::uint8_t,0x140> parameters;
    ModulationFilter filter;
    SourceGain20 gain;
    std::array<std::uint8_t,0x18> tail;
};
static_assert(offsetof(TapeSourceBand,filter)==0x140);
static_assert(offsetof(TapeSourceBand,gain)==0x17c);
static_assert(sizeof(TapeSourceBand)==0x1a8);
struct TapeTwoBandMonoState { std::array<TapeSourceBand,2> bands; };
static_assert(sizeof(TapeTwoBandMonoState)==0x350);
// Actual 0x1405873f0 processing order: second band, then first band.
void processTapeTwoBandMonoBlock32(float*,TapeTwoBandMonoState&) noexcept;
void prepareTapeMonoBand(TapeSourceBand&,float sampleRate,RecoveredFilterType,
    float frequency,float q,float linearGain,float postScale=1.0f,float gainDb=0.0f) noexcept;
struct TapeStereoBand {
    std::array<std::uint8_t,0x140> parameters;
    std::array<ModulationFilter,2> filters;
    SourceGain20 gain;
    std::array<std::uint8_t,0x1c> tail;
};
static_assert(sizeof(TapeStereoBand)==0x1e8);
static_assert(offsetof(TapeStereoBand,gain)==0x1b8);
void processTapeStereoBandBlock32(float* left,float* right,TapeStereoBand&) noexcept;
void applyTapeStereoSourceGain32(float* left,float* right,SourceGain20&) noexcept;
void prepareTapeStereoBand(TapeStereoBand&,float sampleRate,RecoveredFilterType,
    float frequency,float q,float linearGain,float gainDb=0.0f) noexcept;
void setTapeStereoBandCoefficients(TapeStereoBand&,RecoveredFilterType,
    float frequency,float q,float linearGain) noexcept;

struct TapeRingDescriptor {
    float* samples;
    std::int32_t size;
    float sampleRate;
    std::int32_t writeIndex;
    std::uint32_t opaqueTail;
};
static_assert(sizeof(TapeRingDescriptor)==24);
struct TapeFractionalReader {
    TapeRingDescriptor* ring;
    float targetMilliseconds,lastMilliseconds;
    std::uint32_t opaqueFlag;
    float sampleRate,sampleRateCopy,upTime,downTime,upCoefficient,downCoefficient,currentMilliseconds;
};
static_assert(sizeof(TapeFractionalReader)==48);
static_assert(offsetof(TapeFractionalReader,currentMilliseconds)==0x2c);
struct TapeHeadParameters {
    std::array<std::uint8_t,0x88> parameters;
    SourceGain20 left,right;
    float pan,level;
};
static_assert(sizeof(TapeHeadParameters)==0xb8);
static_assert(offsetof(TapeHeadParameters,left)==0x88);

// Exact arithmetic transcribed from the reader loop in 0x14061e5e0. It has
// no separate source function entry; final qualification uses the full entry.
void readTapeHeadBlock32(float* mono,TapeFractionalReader&) noexcept;
void setTapeHeadPanAndLevel(TapeHeadParameters&,float pan,float level) noexcept;
void prepareTapeFractionalReader(TapeFractionalReader&,TapeRingDescriptor&,
                                float rate,float milliseconds) noexcept;
} // namespace reloaded::dsp::timefx::tape
