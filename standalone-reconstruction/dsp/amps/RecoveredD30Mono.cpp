#include "RecoveredD30Mono.hpp"
#include "RecoveredAmpPower.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
float fromBits(std::uint32_t value) noexcept {
    float result; std::memcpy(&result, &value, 4); return result;
}
}
float d30CompensationDecibels(float normalized) noexcept {
    constexpr std::uint32_t xBits[11] {0, 0x3dcccccd, 0x3e4ccccd, 0x3e99999a,
        0x3ecccccd, 0x3f000000, 0x3f19999a, 0x3f333333, 0x3f4ccccd, 0x3f666666, 0x3f800000};
    constexpr std::uint32_t yBits[11] {0xc22e70a4, 0xc207999a, 0xc12c28f6,
        0xc09570a4, 0xc02eb852, 0xbfe8f5c3, 0xbf6b851f, 0xbea8f5c3, 0xbcf5c28f, 0xbe0f5c29, 0};
    for (unsigned point = 1; point < 11; ++point) {
        const float right = fromBits(xBits[point]);
        if (normalized <= right) {
            const float left = fromBits(xBits[point - 1]);
            const float low = fromBits(yBits[point - 1]);
            const float high = fromBits(yBits[point]);
            return ((high - low) / (right - left)) * (normalized - left) + low;
        }
    }
    return fromBits(yBits[10]);
}
void setD30MonoControls(const std::array<float, 4>& controls, D30MonoState& state) noexcept {
    state.controls = controls;
    state.compensationGain = pow10ForAudio(d30CompensationDecibels(controls[2]) * 0.05f);
}
void setD30MonoOutputDecibels(float decibels, D30MonoState& state) noexcept {
    setGainTarget(state.outputGain, state.outputTiming, pow10ForAudio(decibels * 0.05f));
}
void prepareD30Mono(float sampleRate, const std::array<float, 4>& controls,
                    float outputDecibels, D30MonoState& state) noexcept {
    state = D30MonoState {};
    state.outputTiming.sampleRate = state.polarityTiming.sampleRate = sampleRate;
    prepareD30(controls, state.neural);
    setD30MonoControls(controls, state);
    state.outputGain = {0.0f, 0.0f, 0.0f};
    state.polarityGain = {0.0f, 0.0f, 0.0f};
    setD30MonoOutputDecibels(outputDecibels, state);
    setGainTarget(state.polarityGain, state.polarityTiming, 1.0f);
    resetGainToTarget(state.outputGain);
    resetGainToTarget(state.polarityGain);
}
void processD30MonoBlock32(float* samples, D30MonoState& state) noexcept {
    processRingDelayBlock32(samples, state.alignment);
    const float inputGain = pow10ForAudio(-0.75f);
    for (unsigned i = 0; i < 32; ++i) samples[i] = inputGain * samples[i];
    updateD30Condition(state.controls, d30ModelData(), state.neural);
    processD30NeuralBlock32(samples, samples, state.neural);
    for (unsigned i = 0; i < 32; ++i) samples[i] = state.compensationGain * samples[i];
    const float outputGain = pow10ForAudio(0.05f);
    for (unsigned i = 0; i < 32; ++i) samples[i] = outputGain * samples[i];
    processGainBlock32(samples, state.outputGain);
    processGainBlock32(samples, state.polarityGain);
    // Unity active-model fade, followed by the original positive-zero mix
    // and two inactive model buffers at gain zero (finite audio contract).
    for (unsigned i = 0; i < 32; ++i) samples[i] = ((0.0f + samples[i]) + 0.0f) + 0.0f;
}
}
