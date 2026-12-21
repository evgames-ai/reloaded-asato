#pragma once

#include <cstdint>

namespace reloaded::dsp::mod::local_shape0 {

// Isolated arithmetic model. The caller supplies the value AFTER normalization,
// warp and split; this API does not establish a native field or public path.
// Qualified domain: finite binary32 v in [0, 1], sine in [-1, 1], IEEE RN-even.
// No clamp or FP environment change is performed.
float affineAngle(float normalized) noexcept;
float affineOutput(float suppliedSine, std::uint8_t invert) noexcept;

using Sine32 = float (*)(float);
// sine must be a valid callback. This models explicit value arguments, not a
// native receiver, fresh field loads, callback side effects or ABI preservation.
float sampleWithSine(float normalized, std::uint8_t invert, Sine32 sine) noexcept;

// Choosing this platform's ::sinf is an OWN model premise. Its runtime identity
// or bit equivalence with any commercial instance has not been established.
float sampleNormalizedShape0(float normalized, std::uint8_t invert) noexcept;

} // namespace reloaded::dsp::mod::local_shape0
