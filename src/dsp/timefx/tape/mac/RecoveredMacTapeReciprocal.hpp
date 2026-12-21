#pragma once
#include <array>

namespace reloaded::dsp::timefx::tape::mac {
using Float4=std::array<float,4>;

// Pure OWN four-lane estimate, Apple ARM64 only. Each input word has sign0,
// biased exponent1..252; estimate is normal. FPCR must be exactly0 orFZ1,
// inherited without writes/scopes. No defaults, division or numerical fallback.
// Inputs are copied by value. Output is one live exclusive OWN object; it may
// be the object whose values the caller supplied. Publish all four lanes only
// after validation and the literal FRECPE.4s. Any false preserves every byte.
// No allocation/captured pointer/state/Source ABI. FPSR is not rolled back.
bool reciprocalEstimate4(Float4 input,Float4& output) noexcept;
}
