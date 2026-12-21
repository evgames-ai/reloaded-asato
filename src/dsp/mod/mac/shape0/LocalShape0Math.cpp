#include "LocalShape0Math.hpp"

#include <cmath>

namespace reloaded::dsp::mod::local_shape0 {

float affineAngle(float normalized) noexcept {
    return ::fmaf(normalized, 0x1.921fb6p+2f, -0x1.921fb6p+0f);
}

float affineOutput(float suppliedSine, std::uint8_t invert) noexcept {
    const float output = ::fmaf(suppliedSine, .5f, .5f);
    return invert != 0 ? 1.f - output : output;
}

float sampleWithSine(float normalized, std::uint8_t invert, Sine32 sine) noexcept {
    const float angle = affineAngle(normalized);
    const float value = sine(angle);
    return affineOutput(value, invert);
}

float sampleNormalizedShape0(float normalized, std::uint8_t invert) noexcept {
    return sampleWithSine(normalized, invert, &::sinf);
}

} // namespace reloaded::dsp::mod::local_shape0
