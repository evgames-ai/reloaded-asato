#pragma once
#include "RecoveredMacModClock.hpp"

namespace reloaded::dsp::mod::mac {
// Prepared OWN values only: no member defaults, native layout or constructor.
// The unused first word of the native shape array is not represented.
struct MacModChorusShape {
    float upScale,downScale,split,leftSlope,rightSlope,blend;
};
static_assert(std::is_standard_layout_v<MacModChorusShape>
              &&std::is_trivially_copyable_v<MacModChorusShape>);

// Five observed C rate pairs. Uses multiply-before-divide F32 interpolation.
// OWN admission is finite normalized0..1. false preserves result bits.
bool macModChorusRateHertz(float normalizedRate,float& result) noexcept;

// Read the VISUAL C value at the persisted CURRENT phase. No phase advance,
// timeline/context delivery, audio or alternate LFO is performed. The finite
// phase0..1 and shape guards match the renderer below; false preserves result.
bool sampleMacModChorusMeter(float phase,const MacModChorusShape&,
                            float& result) noexcept;

// Emit32 values from OLD phase, advance/wrap32 times, then commit final phase.
// Uses the explicit Mac FMA/add order, independently of the existing PE graph.
// OWN guards: finite phase0..1 (inclusive), nonnegative finite increment,
// finite shape, split strictly between0 and1, finite intermediates/output.
// Only phase/increment are read; only phase is written. Other clock bytes and
// all shape bytes are preserved. false preserves clock AND output bytes.
bool renderMacModChorusTriangle32(float* output,MacModClockState&,
                                 const MacModChorusShape&) noexcept;

// Numerical bridge: context first (using OLD rate/phase), then CURRENT rate,
// direct sync frequency and increment, then32 LFO values and final phase.
// The new increment is used immediately; an old oscillator-cache field does
// not introduce a one-block lag. Timeline advances exactly once per call.
// Caller provides live, initialized, mutually disjoint clock/timeline/shape,
// immutable context and32 writable output floats. No allocation or devices.
// false preserves clock, timeline and output bytes, including padding.
bool processMacModChorusControl32(float* output,MacModClockState&,
                                 MacModClockTimeline&,const ModSourceClock*,
                                 float normalizedRate,const MacModChorusShape&) noexcept;

// IEEE/RN-even/no-fast-math model inherited from RecoveredMacModClock.hpp.
// No private Rate callback, public parameter routing, stereo owner/defaults,
// Chorus delay/filter/mix/audio rendering or native reference admission.
} // namespace reloaded::dsp::mod::mac
