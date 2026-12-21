#include "RecoveredDrive1981.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::drives {
namespace {
float f32(std::uint32_t bits) noexcept { float value; std::memcpy(&value,&bits,4); return value; }
std::uint32_t u32(float value) noexcept { std::uint32_t bits; std::memcpy(&bits,&value,4); return bits; }
#include "Drive1981Tables.inc"
}

const Drive1981Weights& recoveredDrive1981Weights() noexcept {
    static_assert(sizeof(Drive1981Weights) == sizeof(drive1981Words));
    static const Drive1981Weights weights = [] {
        Drive1981Weights result;
        std::memcpy(&result,drive1981Words,sizeof(result));
        return result;
    }();
    return weights;
}

float driveConditionerTanh(float value) noexcept {
    const auto bits = u32(value), magnitudeBits = bits & 0x7fffffff;
    const float magnitude = f32(magnitudeBits);
    const float rounded = 524288.0f + magnitude;
    const unsigned index = u32(rounded) & 0xff;
    const float quantized = rounded - 524288.0f;
    const float residual = magnitude - quantized;
    const float square = residual * residual;
    const float p0 = square * f32(0x3f0002ab);
    const float p = p0 + 1.0f;
    const float q0 = square * f32(0x3e2aa889);
    const float q1 = q0 + 1.0f;
    const float q = q1 * residual;
    const float table = f32(tanhTableWords[index]);
    const float numeratorProduct = p * table;
    const float numerator = numeratorProduct + q;
    const float denominatorProduct = q * table;
    const float denominator = denominatorProduct + p;
    const float result = numerator / denominator;
    const bool saturate = 10.0f <= magnitude && magnitude <= f32(0x7f800000);
    return f32((bits ^ magnitudeBits) | (saturate ? 0x3f800000u : u32(result)));
}

void evaluateDrive1981Conditioner(const float* parameters, const Conditioner1981Weights& weights,
                                 float* output16) noexcept {
    std::array<float,16> hidden;
    for (unsigned output = 0; output < 16; ++output) {
        const float p0 = parameters[0] * weights.dense[output*2];
        const float a0 = p0 + weights.denseBias[output];
        const float p1 = weights.dense[output*2+1] * parameters[1];
        const float a1 = p1 + a0;
        hidden[output] = driveConditionerTanh(a1);
    }
    for (unsigned layer = 0; layer < 2; ++layer) {
        std::array<float,16> next;
        for (unsigned output = 0; output < 16; ++output) {
            float sum = weights.denseBias[(layer+1)*16+output];
            for (unsigned input = 0; input < 16; ++input) {
                const float product = weights.dense[32+layer*256+output*16+input] * hidden[input];
                sum = product + sum;
            }
            next[output] = driveConditionerTanh(sum);
        }
        hidden = next;
    }
    std::memcpy(output16,hidden.data(),sizeof(hidden));
}

void updateDrive1981Targets(const float* conditioning, const Conditioner1981Weights& weights,
                           RecurrentState& state) noexcept {
    state.targetScale = weights.baseScale;
    state.targetBias = weights.baseBias;
    for (unsigned layer = 0; layer < 3; ++layer)
        for (unsigned input = 0; input < 16; ++input)
            for (unsigned output = 0; output < 48; ++output) {
                const auto index = (layer*16+input)*48+output;
                const auto destination = layer*48+output;
                const float scaleProduct = conditioning[input] * weights.projectionScale[index];
                state.targetScale[destination] = scaleProduct + state.targetScale[destination];
                const float biasProduct = conditioning[input] * weights.projectionBias[index];
                state.targetBias[destination] = biasProduct + state.targetBias[destination];
            }
}
} // namespace reloaded::dsp::drives
