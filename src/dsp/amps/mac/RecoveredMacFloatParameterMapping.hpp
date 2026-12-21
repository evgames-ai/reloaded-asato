#pragma once
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// Semantic float-kind-1 descriptor, not a recovered object/ABI layout.
// Passed by value: all operations use an entry snapshot even when an output
// reference aliases a field of the caller's original descriptor or scalar.
struct MacFloatParameterDescriptor {
    float minimum;
    float maximum;
    float interval;
    float skew;
};
static_assert(sizeof(MacFloatParameterDescriptor)==16);
static_assert(std::is_trivially_copyable<MacFloatParameterDescriptor>::value);

// OWN guards, not source clamps: finite fields/scalars; ordered bounds with
// finite positive float width under inherited FPCR; positive nonzero skew;
// normalized operands in [0,1] (both zero signs accepted). Interval may be
// zero, negative or larger than width. A nonpositive interval disables snap.
// Only a nonfinite FINAL result is rejected; transient overflow is permitted.
// On false/rejected, output bits are unchanged. Otherwise only the final
// float reference is assigned. No concurrent-access/atomicity promise.
//
// Source-static plus OWNED A64 tests only; no original-runtime oracle claim.
// Inherits FPCR, no MSR/heap/clock/locks. Requires no fast-math/contraction.
// Ordinary current system log/exp DOUBLE and powf FLOAT are dependencies.
// FP flags, errno, interposition/call order and other libm/platforms excluded.

// Numeric fragment14733d4..1473450. p is the float ALREADY delivered after
// callable+b0 at1473390. Does not recover PropertyProxy/model or that callable.
// Keep public proportion p distinct from incoming native normalized n below.
bool macFloatProportionToPhysical(MacFloatParameterDescriptor,float p,
                                  float& physical) noexcept;

// Closed continuous branch1669cdc..1669d58: same numeric fragment/order as
// above, now with native normalized n. No parameter store/captured callback.
// log/exp skipped for normalized zero or skew1; add of min is NOT fused.
bool macFloatFromNativeNormalized(MacFloatParameterDescriptor,float n,
                                  float& physical) noexcept;

//1669c58 and numeric portion1656c94..cf0: snap uses FMA, followed by clamp,
// normalized ratio and ordinary system powf; skew1 selects the unpowered ratio.
bool macFloatToNativeNormalized(MacFloatParameterDescriptor,float physical,
                                float& nativeNormalized) noexcept;

// Semantic local decision, not an original ABI return value. 'assigned' means
// unequal normalized operands selected the inverse branch; quantization may
// still assign the SAME physical bits. 'unchanged' preserves old physical
// bits, including signed zero. This API does not deliver a source callback.
enum class MacFloatParameterUpdate : std::uint8_t { rejected, unchanged, assigned };
MacFloatParameterUpdate setMacFloatParameterNormalized(
    MacFloatParameterDescriptor,float incomingNativeNormalized,
    float& currentPhysical) noexcept;

} // namespace reloaded::dsp::amps::mac
