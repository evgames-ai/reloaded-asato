#include "RecoveredDriveRecurrent.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::drives {
namespace {
float f32(std::uint32_t bits) noexcept { float value; std::memcpy(&value, &bits, 4); return value; }
float sigmoid(float value) noexcept {
    const float half = 0.5f;
    const float tanh = recurrentRationalTanh(value * half);
    const float product = tanh * half;
    return product + half;
}
}

float recurrentRationalTanh(float value) noexcept {
    // Source constants at 145ce1640/16a0/1700/1820, 1660/16c0/17a0/1880.
    // MAXPS/MINPS choose their second operand for an unordered comparison.
    const float lower = value > -8.0f ? value : -8.0f;
    const float x = 8.0f < lower ? 8.0f : lower;
    const float square = x * x;
    const float p0 = square * f32(0x36616fad);
    const float p1 = p0 + f32(0x3b0cc353);
    const float p2 = p1 * square;
    const float p3 = p2 + f32(0x3df8e2a6);
    const float p4 = p3 * square;
    const float p5 = p4 + f32(0x3f7fff38);
    const float numerator = x * p5;
    const float q0 = square * f32(0x3906fbc3);
    const float q1 = q0 + f32(0x3ca7961c);
    const float q2 = q1 * square;
    const float q3 = q2 + f32(0x3ee8de5c);
    const float q4 = q3 * square;
    const float denominator = q4 + 1.0f;
    return numerator / denominator;
}

void processRecurrentBlock32(float* samples, const RecurrentWeights& weights,
                             RecurrentState& state) noexcept {
    for (unsigned sample = 0; sample < 32; ++sample) {
        for (unsigned j = 0; j < 144; ++j) {
            const float scaleDifference = state.targetScale[j] - state.scale[j];
            const float scaleIncrement = scaleDifference * 0.001f;
            state.scale[j] = scaleIncrement + state.scale[j];
            const float biasDifference = state.targetBias[j] - state.bias[j];
            const float biasIncrement = biasDifference * 0.001f;
            state.bias[j] = biasIncrement + state.bias[j];
        }
        for (unsigned layer = 0; layer < 3; ++layer) {
            std::array<float, 48> scratch;
            for (unsigned j = 0; j < 48; ++j) scratch[j] = weights.biases[layer * 48 + j];
            if (layer == 0) {
                for (unsigned j = 0; j < 24; ++j) {
                    const float product = samples[sample] * weights.input[j];
                    scratch[j] = product + scratch[j];
                }
                for (unsigned input = 0; input < 8; ++input)
                    for (unsigned j = 0; j < 24; ++j) {
                        const float product = state.hidden[input] * weights.recurrentFirst[input * 24 + j];
                        scratch[24 + j] = product + scratch[24 + j];
                    }
            } else {
                for (unsigned input = 0; input < 8; ++input)
                    for (unsigned j = 0; j < 24; ++j) {
                        const unsigned index = (layer - 1) * 8 * 24 + input * 24 + j;
                        const float inputProduct = state.hidden[(layer - 1) * 8 + input] * weights.inputHigher[index];
                        scratch[j] = inputProduct + scratch[j];
                        const float recurrentProduct = state.hidden[layer * 8 + input] * weights.recurrentHigher[index];
                        scratch[24 + j] = recurrentProduct + scratch[24 + j];
                    }
            }
            for (unsigned j = 0; j < 48; ++j) {
                const unsigned index = layer * 48 + j;
                const float product = scratch[j] * state.scale[index];
                scratch[j] = product + state.bias[index];
            }
            std::array<float, 16> gates;
            for (unsigned j = 0; j < 16; ++j) {
                const float sum = scratch[j] + scratch[24 + j];
                gates[j] = sigmoid(sum);
            }
            for (unsigned j = 0; j < 8; ++j) {
                const float recurrent = scratch[40 + j] * gates[j];
                const float preactivation = recurrent + scratch[16 + j];
                const float candidate = recurrentRationalTanh(preactivation);
                const float complement = 1.0f - gates[8 + j];
                const float difference = candidate - state.hidden[layer * 8 + j];
                const float increment = difference * complement;
                const float scaled = increment * 1.0f;
                state.hidden[layer * 8 + j] = scaled + state.hidden[layer * 8 + j];
            }
        }
        std::array<float, 8> products;
        for (unsigned j = 0; j < 8; ++j) products[j] = state.hidden[16 + j] * weights.output[j];
        const float pair0 = products[4] + products[0];
        const float pair1 = products[5] + products[1];
        const float pair2 = products[6] + products[2];
        const float pair3 = products[7] + products[3];
        const float half0 = pair0 + pair1;
        const float half1 = pair2 + pair3;
        const float sum = half0 + half1;
        samples[sample] = sum + weights.outputBias;
    }
}
} // namespace reloaded::dsp::drives
