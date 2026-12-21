#include "RecoveredEqLeaf.hpp"
#include "RecoveredFilterMath.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp {
namespace {

// Scalar CRT trigonometric path used by the reviewed coefficient oracle.
// Constants and operation order come from PE 0x142193090 / 0x142194b30;
// they intentionally differ from the host libm near rounding boundaries.
// This bounded port covers finite nonnegative radians through float(2*pi),
// including signed zero. Outside that reviewed domain it uses host libm.
int doubleExponent(double value) noexcept {
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return int((bits >> 52) & 2047u);
}

double scalarSinPolynomial(double x) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const double x2 = x * x;
    double high = 0x1.71de3a556c734p-19 * x2;
    const double x4 = x2 * x2;
    double low = 0x1.1111111111111p-7 * x2;
    const double x3 = x * x2;
    high = high + -0x1.a01a01a01a01ap-13;
    high = high * x4;
    low = low + -0x1.5555555555555p-3;
    high = high + low;
    high = high * x3;
    return x + high;
}

double scalarCosPolynomial(double x) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const double x2 = x * x;
    double high = -0x1.27e4fb7789f5cp-22 * x2;
    const double x4 = x2 * x2;
    double middle = -0x1.6c16c16c16c16p-10 * x2;
    double low = -0.5 * x2;
    high = high + 0x1.a01a01a01a019p-16;
    high = high * x4;
    middle = middle + 0x1.5555555555555p-5;
    high = high + middle;
    high = high * x4;
    low = low + 1.0;
    return low + high;
}

struct ReducedAngle { double value; int quadrant, initialExponent; };

ReducedAngle reduceEqAngle(float radians) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const double input = radians;
    const double scaled = input * 0x1.45f306dc9c883p-1;
    const double nearest = scaled + 0.5;
    const int quadrant = int(nearest); // nonnegative input through float(2*pi)
    const double turns = quadrant;
    const double mainProduct = turns * 0x1.921fb54400000p+0;
    double head = input - mainProduct;
    const double tailProduct = turns * 0x1.0b4611a626331p-34;
    double reduced = head - tailProduct;
    const int initialExponent = doubleExponent(reduced);
    if (doubleExponent(input) - initialExponent > 15) {
        const double previousHead = head;
        const double correction = turns * 0x1.0b4611a600000p-34;
        double tail = turns * 0x1.3198a2e037073p-69;
        head = head - correction;
        double error = previousHead - head;
        error = error - correction;
        tail = tail - error;
        reduced = head - tail;
    }
    return { reduced, quadrant, initialExponent };
}

float scalarEqSin(float radians) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if (!(radians >= 0.0f && radians <= 0x1.921fb6p+2f))
        return std::sin(radians);
    const double input = radians;
    if (input <= 0x1.921fb54442d18p-1) {
        if (input < 0x1.0p-7) {
            if (input < 0x1.0p-13) return radians;
            double correction = input * input;
            correction = correction * input;
            correction = correction * 0x1.5555555555555p-3;
            return float(input - correction);
        }
        return float(scalarSinPolynomial(input));
    }
    const auto r = reduceEqAngle(radians);
    double output;
    if (r.initialExponent >= 0x3f2)
        output = r.quadrant & 1 ? scalarCosPolynomial(r.value) : scalarSinPolynomial(r.value);
    else if (r.initialExponent > 0x3de) {
        double square = r.value * r.value;
        if (r.quadrant & 1) output = 1.0 - square * 0.5;
        else {
            double correction = 0x1.5555555555555p-3 * r.value;
            correction = correction * square;
            output = r.value - correction;
        }
    } else output = r.quadrant & 1 ? 1.0 : r.value;
    if (r.quadrant & 2) output = 0.0 - output;
    return float(output);
}

float scalarEqCos(float radians) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if (!(radians >= 0.0f && radians <= 0x1.921fb6p+2f))
        return std::cos(radians);
    const double input = radians;
    if (input <= 0x1.921fb54442d18p-1)
        return float(scalarCosPolynomial(input));
    const auto r = reduceEqAngle(radians);
    double output;
    if (r.initialExponent >= 0x3f2)
        output = r.quadrant & 1 ? scalarSinPolynomial(r.value) : scalarCosPolynomial(r.value);
    else if (r.initialExponent > 0x3de) {
        const double square = r.value * r.value;
        if (r.quadrant & 1) {
            double correction = 0x1.5555555555555p-3 * r.value;
            correction = correction * square;
            output = r.value - correction;
        } else output = 1.0 - square * 0.5;
    } else output = r.quadrant & 1 ? r.value : 1.0;
    if ((r.quadrant + 1) & 2) output = 0.0 - output;
    return float(output);
}

// The original EQ leaf advances wet/dry states per sample, before mixing.
// Unlike gain32, an inactive ramp leaves current unchanged; it does not snap.
float advanceEqMixSample(GainState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    constexpr float epsilon = 0x1.4f8b58p-17f;
    const float delta = state.target - state.current;
    if (std::fabs(delta) > epsilon && !(state.remainingSamples <= 0.0f)) {
        const float increment = delta / state.remainingSamples;
        state.current = state.current + increment;
        state.remainingSamples = std::fmax(state.remainingSamples - 1.0f, 0.0f);
    }
    return state.current;
}
} // namespace

float crtFilterSin(float radians) noexcept { return scalarEqSin(radians); }
float crtFilterCos(float radians) noexcept { return scalarEqCos(radians); }

void processEqCascadeChunk4(float* left, float* right, EqCascade11State& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    float* channels[] { left, right };
    for (unsigned channel = 0; channel < 2; ++channel) {
        for (unsigned section = 0; section < 11; ++section) {
            const auto& c = state.coefficients[section];
            auto& s = state.channels[channel][section];
            float z1 = s.z1, z2 = s.z2;
            for (unsigned frame = 0; frame < 4; ++frame) {
                const float input = channels[channel][frame];
                const float firstProduct = input * c.b0;
                const float filtered = firstProduct + z1;
                const float feedforward1 = input * c.b1;
                const float feedback1 = filtered * c.a1;
                const float difference1 = feedforward1 - feedback1;
                z1 = difference1 + z2;
                const float feedforward2 = input * c.b2;
                const float feedback2 = filtered * c.a2;
                z2 = feedforward2 - feedback2;
                const float wet = advanceEqMixSample(s.wet);
                const float dry = advanceEqMixSample(s.dry);
                const float dryProduct = dry * input;
                const float wetProduct = wet * filtered;
                channels[channel][frame] = dryProduct + wetProduct;
            }
            s.z1 = z1;
            s.z2 = z2;
        }
    }
}

EqBiquadCoefficients makeEqType4Coefficients(float frequency, float q,
                                           float linearGain, float referenceRate) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    // Every literal below is observed in the helper's PE data references.
    constexpr float twoPi = 0x1.921fb6p+2f; // bits 0x40c90fdb
    const float limitedGain = std::fmax(1.0e-8f, linearGain);
    const float angularNumerator = frequency * twoPi;
    const float angularFrequency = angularNumerator / referenceRate;
    const float amplitudeRoot = std::sqrt(limitedGain);
    const float sine = scalarEqSin(angularFrequency);
    const float twiceQ = q * 2.0f;
    const float alpha = sine / twiceQ;
    const float cosine = scalarEqCos(angularFrequency);
    const float cosineTerm = cosine * -2.0f;
    const float alphaOverAmplitude = alpha / amplitudeRoot;
    const float alphaTimesAmplitude = alpha * amplitudeRoot;
    const float denominator = alphaOverAmplitude + 1.0f;
    const float reciprocal = 1.0f / denominator;
    EqBiquadCoefficients result;
    result.b0 = (alphaTimesAmplitude + 1.0f) * reciprocal;
    result.b2 = (1.0f - alphaTimesAmplitude) * reciprocal;
    result.a2 = (1.0f - alphaOverAmplitude) * reciprocal;
    result.b1 = reciprocal * cosineTerm;
    result.a1 = result.b1;
    return result;
}

} // namespace reloaded::dsp
