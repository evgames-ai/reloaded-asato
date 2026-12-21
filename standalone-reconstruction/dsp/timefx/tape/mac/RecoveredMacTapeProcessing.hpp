#pragma once
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::timefx::tape::mac {

// Independent OWN physical views. No Source ABI, owner layout, defaults,
// preparation, model, gain, public mapper, profile selection or Native routing.
// Each audio view must contain exactly32 live aligned floats. The caller owns
// object lifetime, full mapped spans and exclusive access for the entire call.
struct ReadBlock32 { const float* data; std::size_t frames; };
struct WriteBlock32 { float* data; std::size_t frames; };

struct GateCoefficients {
    float fast,slow,opening,closing,threshold;
};
struct GateHistory { float fastPower,slowPower,envelope; };
struct GateView { const GateCoefficients* coefficients; GateHistory* history; };

// The same physical Biquad adapter can occupy either mono core position.
// Callers must retain band1 -> its separate scale/gain -> band0 -> its separate
// scale/gain. This API intentionally does not combine the two positions.
struct BiquadCoefficients { float b0,b1,b2,a1,a2; };
struct BiquadHistory { float z1,z2; };
struct BiquadView { const BiquadCoefficients* coefficients; BiquadHistory* history; };

struct ReaderParameters {
    float targetMilliseconds,sampleRate,upCoefficient,downCoefficient;
};
struct ReaderHistory { float currentMilliseconds,lastMilliseconds; };
struct RingReadView {
    const float* samples;
    std::size_t size;
    std::int32_t writeIndex; // Captured once, constant for this32-frame call.
};
struct ReaderView {
    const ReaderParameters* parameters;
    ReaderHistory* history;
    RingReadView ring;
};

// macOS ARM64 only. FPCR must be exactly0 or01000000; inherited unchanged,
// without a new FZ scope. FPSR may accrue arithmetic flags. The independent
// numeric claims cover normal/zero arithmetic plus explicitly named dyadic
// inheritance witnesses, not general native subnormal or FP-mode parity.
// All finite physical coefficients are accepted; no public interval is inferred.
// Nonfinite inputs/fields/visited ring samples/intermediates are rejected.
//
// Every new API below stages output and history on the stack. Any false leaves
// the caller's ENTIRE output and history unchanged, including late failures.
// This transactional error policy is OWN and differs from the underlying Comp
// leaf's prefix-write policy; it is not a claim about native error returns.
// No allocation, locks, numerical provider, hidden mutable global or fallback.
//
// Downmix permits exact out==left or out==right, otherwise disjoint spans.
// Input spans must themselves be exactly equal or disjoint. Shifted partial
// overlap is rejected even though staging could support some such aliases.
bool downmixBlock32(WriteBlock32 out,ReadBlock32 left,ReadBlock32 right) noexcept;

// Gate audio==detector is supported, otherwise they must be disjoint. Both
// blocks and both physical objects must be mutually disjoint apart from that
// exact block alias. Detector pass precedes envelope and audio multiplication.
bool gateBlock32(WriteBlock32 audio,ReadBlock32 detector,GateView) noexcept;

// Audio, coefficients and history are disjoint. Copies just five coefficients
// and two histories to the already-reviewed Comp Biquad leaf, runs that leaf
// on a local32-float block, then publishes only audio/z1/z2 on success.
bool biquadBlock32(WriteBlock32 audio,BiquadView) noexcept;

// Output, parameters, history and the ENTIRE ring span are mutually disjoint.
// Ring size is1..INT32_MAX and writeIndex in[0,size). Time target/current/last
// are nonnegative finite; rate is positive finite. Per-frame conversion must
// fit signed32, raw index arithmetic must fit signed32, and BOTH indices after
// the native single negative wrap must be within the ring. No positive modulo
// or arbitrary repeated wrap is added. Only visited ring samples are read and
// checked; unused ring cells are not scanned. Incoming output is write-only.
bool readerBlock32(WriteBlock32 out,ReaderView) noexcept;

} // namespace reloaded::dsp::timefx::tape::mac
