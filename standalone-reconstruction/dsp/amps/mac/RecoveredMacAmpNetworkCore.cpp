#include "RecoveredMacAmpNetworkCore.hpp"
#include <arm_neon.h>
#include <cstdint>
#include <cstring>

#if !defined(__aarch64__) || !defined(__APPLE__)
#error This Mac network core requires Apple ARM64 NEON.
#endif

namespace reloaded::dsp::amps::mac {
namespace {

float fromBits(std::uint32_t word) noexcept {
    float value;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}

// [16b0200..16b0288], retaining each fused boundary and coefficient bit pattern.
struct Rational { float32x4_t numerator, denominator; };
inline Rational horner(float32x4_t x) noexcept {
    const auto z = vmulq_f32(x, x);
    auto p = vfmaq_f32(vdupq_n_f32(fromBits(0x3b0cc353)),
                       vdupq_n_f32(fromBits(0x36616fad)), z);
    p = vfmaq_f32(vdupq_n_f32(fromBits(0x3df8e2a6)), z, p);
    p = vfmaq_f32(vdupq_n_f32(fromBits(0x3f7fff38)), z, p);
    auto q = vfmaq_f32(vdupq_n_f32(fromBits(0x3ca7961c)),
                       vdupq_n_f32(fromBits(0x3906fbc3)), z);
    q = vfmaq_f32(vdupq_n_f32(fromBits(0x3ee8de5c)), z, q);
    q = vfmaq_f32(vdupq_n_f32(1.f), z, q);
    return {p, q};
}

inline float32x4_t clampEight(float32x4_t x) noexcept {
    return vminq_f32(vmaxq_f32(x, vdupq_n_f32(-8.f)), vdupq_n_f32(8.f));
}

// [16b028c..16b02ac]: the half factor precedes the reciprocal products.
inline float32x4_t sigmoid4(float32x4_t sum) noexcept {
    const auto half = vdupq_n_f32(.5f);
    const auto x = clampEight(vmulq_f32(sum, half));
    const auto pq = horner(x);
    const auto r0 = vrecpeq_f32(pq.denominator);
    const auto e1 = vrecpsq_f32(pq.denominator, r0);
    const auto r1 = vmulq_f32(e1, r0);
    const auto e2 = vrecpsq_f32(pq.denominator, r1);
    const auto xHalf = vmulq_f32(x, half);
    const auto partial = vmulq_f32(xHalf, r1);
    const auto t = vmulq_f32(e2, partial);
    return vfmaq_f32(half, pq.numerator, t);
}

// [16b05b4..16b0630]: candidate is never independently rounded. P*t-h and
// h+(1-update)*delta are two distinct fused operations.
inline float32x4_t updateHidden4(float32x4_t incoming, float32x4_t recurrent,
                                float32x4_t reset, float32x4_t update,
                                float32x4_t hidden) noexcept {
    const auto candidateInput = vfmaq_f32(incoming, recurrent, reset);
    const auto x = clampEight(candidateInput);
    const auto pq = horner(x);
    const auto r0 = vrecpeq_f32(pq.denominator);
    const auto e1 = vrecpsq_f32(pq.denominator, r0);
    const auto r1 = vmulq_f32(e1, r0);
    const auto e2 = vrecpsq_f32(pq.denominator, r1);
    const auto partial = vmulq_f32(x, r1);
    const auto t = vmulq_f32(e2, partial);
    const auto inverseUpdate = vsubq_f32(vdupq_n_f32(1.f), update);
    const auto delta = vfmaq_f32(vnegq_f32(hidden), pq.numerator, t);
    return vfmaq_f32(hidden, inverseUpdate, delta);
}

inline float pairwiseFour(float32x4_t products) noexcept {
    // FADDP.4s then FADDP.2s, not vaddvq (compiler-dependent reduction tree).
    const auto pairs = vpaddq_f32(products, products);
    return vpadds_f32(vget_low_f32(pairs));
}
} // namespace

void processMacAmpNetworkBlock32(const float* input, float* output,
                                const NetworkWeights& weights,
                                NetworkCondition& condition,
                                NetworkState& recurrent) noexcept {
    auto& hidden = recurrent.hidden;
    auto& scratch = recurrent.scratch;
    const auto smooth = vdupq_n_f32(fromBits(0x3a83126f));
    for (unsigned frame = 0; frame < 32; ++frame) {
        // [16afc5c..16afd44]: FSUB followed by FMLA; no separately-rounded step.
        for (unsigned i = 0; i < 288; i += 4) {
            const auto scale = vld1q_f32(condition.currentScale.data() + i);
            const auto offset = vld1q_f32(condition.currentOffset.data() + i);
            const auto ds = vsubq_f32(vld1q_f32(condition.targetScale.data() + i), scale);
            const auto db = vsubq_f32(vld1q_f32(condition.targetOffset.data() + i), offset);
            vst1q_f32(condition.currentScale.data() + i, vfmaq_f32(scale, smooth, ds));
            vst1q_f32(condition.currentOffset.data() + i, vfmaq_f32(offset, smooth, db));
        }
        const float sample = input[frame];
        for (unsigned layer = 0; layer < 3; ++layer) {
            const unsigned base = layer * 96;
            std::memcpy(scratch.data(), weights.biases.data() + base, 96 * sizeof(float));
            if (layer == 0)
                for (unsigned gate = 0; gate < 48; gate += 4)
                    vst1q_f32(scratch.data() + gate,
                        vfmaq_n_f32(vld1q_f32(scratch.data() + gate),
                                     vld1q_f32(weights.input.data() + gate), sample));
            // [16afe60..16aff50] and upper loop: input-neuron major. Each gate
            // sees old same-layer hidden; a whole layer updates only afterwards.
            for (unsigned neuron = 0; neuron < 16; ++neuron) {
                const float h = hidden[layer * 16 + neuron];
                const unsigned wbase = layer == 0 ? neuron * 48 : (layer - 1) * 768 + neuron * 48;
                const float* recurrent = layer == 0 ? weights.recurrentFirst.data()
                                                    : weights.recurrentUpper.data();
                for (unsigned gate = 0; gate < 48; gate += 4) {
                    if (layer != 0)
                        vst1q_f32(scratch.data() + gate,
                            vfmaq_n_f32(vld1q_f32(scratch.data() + gate),
                                vld1q_f32(weights.inputUpper.data() + wbase + gate),
                                hidden[(layer - 1) * 16 + neuron]));
                    vst1q_f32(scratch.data() + 48 + gate,
                        vfmaq_n_f32(vld1q_f32(scratch.data() + 48 + gate),
                            vld1q_f32(recurrent + wbase + gate), h));
                }
            }
            for (unsigned gate = 0; gate < 96; gate += 4)
                vst1q_f32(scratch.data() + gate,
                    vfmaq_f32(vld1q_f32(condition.currentOffset.data() + base + gate),
                        vld1q_f32(condition.currentScale.data() + base + gate),
                        vld1q_f32(scratch.data() + gate)));
            for (unsigned gate = 0; gate < 32; gate += 4)
                vst1q_f32(scratch.data() + 96 + gate,
                    sigmoid4(vaddq_f32(vld1q_f32(scratch.data() + 48 + gate),
                                      vld1q_f32(scratch.data() + gate))));
            for (unsigned neuron = 0; neuron < 16; neuron += 4)
                vst1q_f32(hidden.data() + layer * 16 + neuron,
                    updateHidden4(vld1q_f32(scratch.data() + 32 + neuron),
                        vld1q_f32(scratch.data() + 80 + neuron),
                        vld1q_f32(scratch.data() + 96 + neuron),
                        vld1q_f32(scratch.data() + 112 + neuron),
                        vld1q_f32(hidden.data() + layer * 16 + neuron)));
        }
        // [16b1344..16b13a0] four independent 4-product FADDP reductions.
        float sums[4];
        for (unsigned group = 0; group < 4; ++group)
            sums[group] = pairwiseFour(vmulq_f32(vld1q_f32(hidden.data() + 32 + group * 4),
                                                vld1q_f32(weights.output.data() + group * 4)));
        float result = sums[0] + weights.outputBias;
        const float middle = sums[1] + sums[2];
        result = result + middle;
        output[frame] = sums[3] + result;
    }
}
} // namespace reloaded::dsp::amps::mac
