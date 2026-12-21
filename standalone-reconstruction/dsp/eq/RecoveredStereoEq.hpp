#pragma once
#include "RecoveredDynamicEq.hpp"
#include "../RecoveredGain.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::eq {
struct StereoRing128 {
    std::array<std::array<float,128>,2> history{};
    std::uint32_t index=0,delay=0;
};
struct BypassFade {
    GainState wet{1.f,1.f,0.f},dry{0.f,0.f,0.f};
    GainTiming wetTiming{48000.f,50.f},dryTiming{48000.f,50.f};
    std::uint8_t current=0,requested=0,transitioning=0,reserved=0;
};
struct EqBankState {DynamicEqState dynamic;StereoRing128 dryAlignment;BypassFade bypass;};
struct EqComboState {
    std::array<EqBankState,3> banks;
    std::array<StereoRing128,3> alignment;
    std::array<GainState,3> fade;
    std::array<GainTiming,3> timing{{{48000.f,50.f},{48000.f,50.f},{48000.f,50.f}}};
    std::int32_t current=0,requested=0;
    std::uint32_t transitioning=0;
};
struct StereoEqState {EqComboState combo;StereoRing128 dryAlignment;BypassFade bypass;};
struct EqBankParameters {
    std::array<float,9> bandDecibels{};
    float highpass=20.f,lowpass=20000.f;
    bool bypassed=false;
};
struct StereoEqParameters {
    std::array<EqBankParameters,3> banks;
    std::int32_t selected=0;
    bool bypassed=false;
};
void processEqBankBlock32(float*,float*,EqBankState&) noexcept;
void processEqComboBlock32(float*,float*,EqComboState&) noexcept;
void processStereoEqBlock32(float*,float*,StereoEqState&) noexcept;
void prepareStereoEq48k(const StereoEqParameters&,StereoEqState&) noexcept;
void setStereoEqParameters(const StereoEqParameters&,StereoEqState&) noexcept;
}
