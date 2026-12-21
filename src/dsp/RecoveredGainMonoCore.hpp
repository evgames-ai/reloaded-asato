#pragma once

#include "RecoveredGain.hpp"

namespace reloaded::dsp {

// Only the GainMono processor's active arithmetic and two callback setters.
// This excludes the module's parameter scheduler, wet/dry mixer and bypass.
// dB conversion uses the recovered CRT base-10 path for finite dB [-640,640].
// Other inputs fall back to local libm and are not claimed bit-equivalent.
class GainMonoCore {
public:
    GainMonoCore() noexcept;

    // Recovered preparation establishes sample rates, applies both callbacks,
    // then snaps both smoother states to target without a startup ramp.
    // The caller decides device validity; source sample-rate error handling is
    // part of the unimplemented module/mixer, not this arithmetic core.
    void prepare(float sampleRate, float decibels, float polarityControl) noexcept;
    void setDecibels(float decibels) noexcept;
    void setPolarityControl(float control) noexcept;
    void reset() noexcept;
    void processBlock32(float* samples) noexcept;

    const GainState& magnitudeState() const noexcept { return magnitude; }
    const GainState& polarityState() const noexcept { return polarity; }
    const GainTiming& magnitudeTiming() const noexcept { return magnitudeClock; }
    const GainTiming& polarityTiming() const noexcept { return polarityClock; }

private:
    GainState magnitude, polarity;
    GainTiming magnitudeClock, polarityClock;
};

} // namespace reloaded::dsp
