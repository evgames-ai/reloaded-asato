#include "RecoveredEarlyReflections.hpp"
#include "../RecoveredGain.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx {
namespace {

void applyGain(float* samples, Smoother20& smoother) noexcept {
    GainState gain { smoother.current, smoother.target, smoother.remainingSamples };
    processGainBlock32(samples, gain);
    smoother.current = gain.current;
    smoother.target = gain.target;
    smoother.remainingSamples = gain.remainingSamples;
}

void setTarget(Smoother20& smoother, float target) noexcept {
    GainState gain { smoother.current, smoother.target, smoother.remainingSamples };
    const GainTiming timing { smoother.sampleRate, smoother.smoothingMilliseconds };
    setGainTarget(gain, timing, target);
    smoother.current = gain.current;
    smoother.target = gain.target;
    smoother.remainingSamples = gain.remainingSamples;
}

// The source uses two memcpy calls, including valid zero-size one-past-end
// copies. Retain the source's inclusive end sentinel rather than masking it.
void ringWrite(std::array<float, earlyRingSize>& ring, std::uint32_t& index,
               const float* input) noexcept {
    const auto first = std::min<std::size_t>(earlyBlockSize, earlyRingSize - index);
    const auto rest = earlyBlockSize - first;
    std::memcpy(ring.data() + index, input, first * sizeof(float));
    std::memcpy(ring.data(), input + first, rest * sizeof(float));
    index = static_cast<std::uint32_t>(rest == 0 ? index + earlyBlockSize : rest);
}

void ringRead(const std::array<float, earlyRingSize>& ring, std::uint32_t& index,
              float* output) noexcept {
    const auto first = std::min<std::size_t>(earlyBlockSize, earlyRingSize - index);
    const auto rest = earlyBlockSize - first;
    std::memcpy(output, ring.data() + index, first * sizeof(float));
    std::memcpy(output + first, ring.data(), rest * sizeof(float));
    index = static_cast<std::uint32_t>(rest == 0 ? index + earlyBlockSize : rest);
}

} // namespace

bool prepareEarlyReflections(EarlyReflectionsState& state, float sampleRate,
                             float predelayMilliseconds) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if (!(sampleRate >= 8000.0f && sampleRate <= 96000.0f
          && predelayMilliseconds >= 0.0f && predelayMilliseconds <= 1000.0f))
        return false;
    constexpr std::array<float, 16> timesLeft {
        .2373f,39.9944f,50.4337f,60.4492f,72.1229f,81.2952f,88.5753f,89.9793f,
        98.4186f,100.5342f,116.8579f,121.1154f,123.13f,128.1909f,133.6042f,137.3612f
    };
    constexpr std::array<float, 16> timesRight {
        0.0f,39.7221f,49.4078f,60.7569f,72.9999f,80.6713f,87.61f,90.7268f,
        97.6f,100.0052f,117.7336f,120.549f,122.6907f,127.6923f,133.8727f,137.9908f
    };
    constexpr std::array<float, 16> gainsLeft {
        -.9086f,-.7221f,.4391f,.3621f,-.7306f,-.4338f,-.3072f,.2853f,
        -.4112f,.3808f,.2148f,-.4989f,.3879f,.2428f,.3525f,-.6324f
    };
    constexpr std::array<float, 16> gainsRight {
        -.8681f,-.7148f,.4241f,.3431f,-.6949f,-.4664f,-.2895f,.2972f,
        -.4277f,.4236f,.2008f,-.4793f,.3506f,.2195f,.3506f,-.6298f
    };
    state.sampleRate = sampleRate;
    state.tapScale = 1.0f;
    auto& tables = state.tables;
    tables.timesLeft = timesLeft;
    tables.timesRight = timesRight;
    tables.gainsLeft = tables.gainsCopyLeft = gainsLeft;
    tables.gainsRight = tables.gainsCopyRight = gainsRight;
    const float normalization = 1.0f / std::fmax(timesLeft.back(), timesRight.back());
    for (std::size_t i = 0; i < earlyTapCount; ++i) {
        const float proportionLeft = normalization * timesLeft[i];
        const float proportionRight = normalization * timesRight[i];
        tables.shapedGainsLeft[i] = ((1.0f - proportionLeft) * .2173913f
                                    + proportionLeft * 1.6491001f) * gainsLeft[i];
        tables.shapedGainsRight[i] = ((1.0f - proportionRight) * .2173913f
                                     + proportionRight * 1.6491001f) * gainsRight[i];
        state.taps.gainLeft[i] = gainsLeft[i];
        // The actual prepare call at 0x142180892 passes the left-gain
        // pointer as both coefficient arguments. Retain that observation;
        // later parameter handlers may replace either coefficient array.
        state.taps.gainRight[i] = gainsLeft[i];
        const float samplesLeft = std::floor((.001f * timesLeft[i]) * sampleRate);
        const float samplesRight = std::floor((.001f * timesRight[i]) * sampleRate);
        state.taps.readLeft[i] = 16384u - 64u - static_cast<std::uint32_t>(samplesLeft);
        state.taps.readRight[i] = 16384u - 64u - static_cast<std::uint32_t>(samplesRight);
    }
    state.taps.writeLeft = state.taps.writeRight = 16384;
    state.taps.ringLeft.fill(0.0f);
    state.taps.ringRight.fill(0.0f);
    auto& predelay = state.predelay;
    predelay.sampleRate = sampleRate;
    const float delayMs = std::fmax(predelayMilliseconds, 1.0f) + 1.333f;
    const float delaySamples = std::floor((delayMs * .001f) * sampleRate);
    predelay.delay.fill(std::max<std::uint32_t>(32, static_cast<std::uint32_t>(delaySamples)));
    predelay.activeHead = 0;
    predelay.gains[0].sampleRate = sampleRate;
    setTarget(predelay.gains[0], 1.0f);
    predelay.gains[0].current = predelay.gains[0].target;
    predelay.gains[0].remainingSamples = 0.0f;
    predelay.gains[1].sampleRate = sampleRate;
    setTarget(predelay.gains[1], 0.0f);
    predelay.gains[1].current = predelay.gains[1].target;
    predelay.gains[1].remainingSamples = 0.0f;
    predelay.pending = 0;
    return true;
}

bool resetEarlyReflections(EarlyReflectionsState& state, float sampleRate,
                           float predelayMilliseconds, float smoothingMilliseconds) noexcept {
    if (!(sampleRate >= 8000.0f && sampleRate <= 96000.0f
          && predelayMilliseconds >= 0.0f && predelayMilliseconds <= 1000.0f
          && smoothingMilliseconds > 0.0f && smoothingMilliseconds <= 1000.0f))
        return false;
    state = {};
    for (auto& gain : state.predelay.gains)
        gain.smoothingMilliseconds = smoothingMilliseconds;
    return prepareEarlyReflections(state, sampleRate, predelayMilliseconds);
}

bool setEarlyPredelayMilliseconds(EarlyReflectionsState& state, float milliseconds) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto& predelay = state.predelay;
    if (!(milliseconds >= 0.0f && milliseconds <= 1000.0f
          && predelay.sampleRate >= 8000.0f && predelay.sampleRate <= 96000.0f)
        || predelay.activeHead > 1)
        return false;
    const float delayMs = std::fmax(milliseconds, 1.0f) + 1.333f;
    const float samples = std::floor((delayMs * .001f) * predelay.sampleRate);
    predelay.delay[1 - predelay.activeHead] =
        std::max<std::uint32_t>(32, static_cast<std::uint32_t>(samples));
    if (predelay.pending == 0) {
        setTarget(predelay.gains[predelay.activeHead], 0.0f);
        predelay.pending = 1;
    }
    return true;
}

void processPredelayBlock32(float* samples, CrossfadePredelay& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float, earlyBlockSize> head0, head1;
    for (std::size_t i = 0; i < earlyBlockSize; ++i) {
        head0[i] = state.ring[(state.writeIndex - state.delay[0] + i) & 0x3fff];
        head1[i] = state.ring[(state.writeIndex - state.delay[1] + i) & 0x3fff];
    }
    applyGain(head0.data(), state.gains[0]);
    applyGain(head1.data(), state.gains[1]);
    if (state.pending != 0) {
        constexpr float epsilon = 0x1.4f8b58p-17f;
        const auto& selected = state.gains[state.activeHead];
        if (!(std::fabs(selected.target - selected.current) > epsilon
              && !(selected.remainingSamples <= 0.0f))) {
            state.activeHead = 1u - state.activeHead;
            setTarget(state.gains[state.activeHead], 1.0f);
            state.pending = 0;
        }
    }
    for (std::size_t i = 0; i < earlyBlockSize; ++i) {
        state.ring[state.writeIndex] = samples[i];
        state.writeIndex = (state.writeIndex + 1) & 0x3fff;
        samples[i] = head1[i] + head0[i];
    }
}

void processStereoTap16Block32(float* left, float* right, const float* mono,
                               StereoTap16& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    ringWrite(state.ringLeft, state.writeLeft, mono);
    ringWrite(state.ringRight, state.writeRight, mono);
    std::fill_n(left, earlyBlockSize, 0.0f);
    std::fill_n(right, earlyBlockSize, 0.0f);
    std::array<float, earlyBlockSize> tapLeft, tapRight;
    for (std::size_t tap = 0; tap < earlyTapCount; ++tap) {
        ringRead(state.ringLeft, state.readLeft[tap], tapLeft.data());
        ringRead(state.ringRight, state.readRight[tap], tapRight.data());
        for (std::size_t i = 0; i < earlyBlockSize; ++i) {
            left[i] = state.gainLeft[tap] * tapLeft[i] + left[i];
            right[i] = state.gainRight[tap] * tapRight[i] + right[i];
        }
    }
}

void processEarlyReflectionsBlock32(float* left, float* right,
                                    EarlyReflectionsState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (std::size_t i = 0; i < earlyBlockSize; ++i)
        state.monoScratch[i] = ((left[i] + right[i]) * 0.5f) * 0.25f;
    processPredelayBlock32(state.monoScratch.data(), state.predelay);
    processStereoTap16Block32(state.leftScratch.data(), state.rightScratch.data(),
                              state.monoScratch.data(), state.taps);
    std::copy(state.leftScratch.begin(), state.leftScratch.end(), left);
    std::copy(state.rightScratch.begin(), state.rightScratch.end(), right);
}

} // namespace reloaded::dsp::timefx
