#include "RecoveredCrtTanh.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::compressor {
namespace {
std::uint32_t bits(float value) noexcept {std::uint32_t b; std::memcpy(&b, &value, 4); return b;}
float value(std::uint32_t bits) noexcept {float f; std::memcpy(&f, &bits, 4); return f;}
constexpr float expHigh[32] {
    0x1p+0f, 0x1.058p+0f, 0x1.0bp+0f, 0x1.11p+0f, 0x1.17p+0f, 0x1.1dp+0f, 0x1.238p+0f, 0x1.298p+0f,
    0x1.3p+0f, 0x1.37p+0f, 0x1.3d8p+0f, 0x1.448p+0f, 0x1.4b8p+0f, 0x1.53p+0f, 0x1.5a8p+0f, 0x1.62p+0f,
    0x1.6ap+0f, 0x1.718p+0f, 0x1.7ap+0f, 0x1.82p+0f, 0x1.8a8p+0f, 0x1.93p+0f, 0x1.9cp+0f, 0x1.a5p+0f,
    0x1.ae8p+0f, 0x1.b78p+0f, 0x1.c18p+0f, 0x1.cbp+0f, 0x1.d58p+0f, 0x1.df8p+0f, 0x1.eap+0f, 0x1.f5p+0f
};
constexpr float expLow[32] {
    0x0p+0f, 0x1.b0d310p-12f, 0x1.561b3ep-10f, 0x1.80e808p-11f,
    0x1.5c1e3cp-11f, 0x1.21cc5ap-10f, 0x1.e9b9c0p-14f, 0x1.a77d46p-10f,
    0x1.bf828cp-10f, 0x1.a73738p-12f, 0x1.a99304p-10f, 0x1.821818p-10f,
    0x1.f6b54cp-10f, 0x1.0ad5a6p-10f, 0x1.83eea4p-11f, 0x1.1fac0ep-10f,
    0x1.3cccf0p-13f, 0x1.dd7a3ap-10f, 0x1.1473e8p-12f, 0x1.626652p-10f,
    0x1.39508ap-10f, 0x1.cdec32p-10f, 0x1.2460a8p-10f, 0x1.40ec8ep-10f,
    0x1.3f32b0p-13f, 0x1.ddbcbep-10f, 0x1.9bdd80p-12f, 0x1.c8373ap-10f,
    0x1.8dcf80p-16f, 0x1.25ccdep-10f, 0x1.2be8a8p-10f, 0x1.d96da0p-14f
};
}

float crtTanh(float input) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const auto raw = bits(input);
    const auto absolute = raw & 0x7fffffffu;
    if (absolute < 0x39000000u) return input;
    if (absolute > 0x7f800000u) return value(raw | 0x00400000u);
    const float sign = raw == absolute ? 1.0f : -1.0f;
    float y = sign * input;
    float result = 1.0f;
    if (y > 10.0f) return result * sign;
    if (y <= 1.0f) {
        float square = y * y;
        const float cube = square * y;
        float numerator, denominator;
        if (0x1.ccccccp-1f > y) {
            numerator = square * 0x1.9a56fap-15f;
            numerator = numerator - 0x1.7f793cp-10f;
            numerator = numerator * square;
            denominator = square * 0x1.5eed38p-2f;
            numerator = numerator - 0x1.20b1c0p-2f;
            denominator = denominator + 0x1.b10aa0p-1f;
        } else {
            numerator = square * 0x1.4113b0p-15f;
            numerator = numerator - 0x1.431c00p-10f;
            numerator = numerator * square;
            denominator = square * 0x1.2b8cbep-2f;
            numerator = numerator - 0x1.ecf362p-3f;
            denominator = denominator + 0x1.71b6c0p-1f;
        }
        numerator = numerator * cube;
        numerator = numerator / denominator;
        result = numerator + y;
    } else {
        y = y + y;
        float scaled = y * 0x1.715476p+5f;
        scaled = scaled > 0.0f ? scaled + 0.5f : scaled - 0.5f;
        const int n = static_cast<int>(scaled); // cvttss2si, bounded here
        const unsigned index = static_cast<unsigned>(n) & 31u;
        const int exponent = (n & -32) / 32;
        const int half = exponent / 2;
        float reduced = float(n) * 0x1.62e000p-6f;
        reduced = y - reduced;
        const float tail = float(-n) * 0x1.0bfbe8p-20f;
        const float scaleFirst = value(static_cast<std::uint32_t>(half + 127) << 23);
        const float scaleSecond = value(static_cast<std::uint32_t>(exponent - half + 127) << 23);
        float x = tail + reduced;
        float polynomial = x;
        x = x * x;
        polynomial = polynomial * 0x1.555556p-3f;
        polynomial = polynomial + 0.5f;
        polynomial = polynomial * x;
        const float tableHigh = expHigh[index];
        const float tableLow = expLow[index];
        const float tableSum = tableLow + tableHigh;
        polynomial = polynomial + tail;
        polynomial = polynomial + reduced;
        polynomial = polynomial * tableSum;
        polynomial = polynomial + tableLow;
        polynomial = polynomial + tableHigh;
        polynomial = polynomial * scaleFirst;
        polynomial = polynomial * scaleSecond;
        polynomial = polynomial + 1.0f;
        float quotient = 2.0f / polynomial;
        result = 1.0f - quotient;
    }
    return result * sign;
}
}
