#include "RecoveredGainMonoCore.hpp"
#include "amps/RecoveredAmpPower.hpp"

#include <cmath>

namespace reloaded::dsp {

GainMonoCore::GainMonoCore() noexcept
    : magnitude { 0.0f, 0.0f, 0.0f }, polarity { 0.0f, 0.0f, 0.0f },
      magnitudeClock { 48000.0f, 20.0f }, polarityClock { 48000.0f, 100.0f } {}

void GainMonoCore::prepare(float sampleRate, float decibels, float polarityControl) noexcept {
    magnitudeClock.sampleRate = sampleRate;
    polarityClock.sampleRate = sampleRate;
    setDecibels(decibels);
    setPolarityControl(polarityControl);
    reset();
}

void GainMonoCore::setDecibels(float decibels) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float exponent = decibels * 0.05f;
    // Callback 0x1405815d0 loads base 10 and calls CRT helper 0x141644c60.
    // Reviewed base-10 CRT path, qualified for finite exponents [-32,32].
    const float target = amps::pow10ForAudio(exponent);
    setGainTarget(magnitude, magnitudeClock, target);
}

void GainMonoCore::setPolarityControl(float control) noexcept {
    const float rounded = std::round(control);
    const float target = rounded > 0.0f ? -1.0f : 1.0f;
    setGainTarget(polarity, polarityClock, target);
}

void GainMonoCore::reset() noexcept {
    resetGainToTarget(magnitude);
    resetGainToTarget(polarity);
}

void GainMonoCore::processBlock32(float* samples) noexcept {
    // Source mixer active branch 0x1405fdf99 invokes these in this order on
    // channel 0. Do not combine gains: two multiplies have two roundings.
    processGainBlock32(samples, magnitude);
    processGainBlock32(samples, polarity);
}

} // namespace reloaded::dsp
