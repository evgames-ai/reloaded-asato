#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#if defined(__FAST_MATH__)
#error "ExperimentalMacInputGate requires ordinary IEEE floating-point semantics"
#endif

// OWN portable numerical composition, not the commercial Module/Impl ABI.
// Evidence: selected kernel 17296b4..1729c28, prepare numerical stores
// 172d274..172d354, callback 172e950..172eb5c and the selected112B literals.
// The selected-CF import join names logf/expf; its runtime binding, public dB
// conversion and cold wrapper order are separate questions. No stored pointer
// is invoked here. Seed -> prepare -> callback is NOT an implicit operation.
//
// Use C++17, no fast-math, default round-to-nearest, and contraction disabled
// for callers. Explicit std::fma is intentional. The small volatile stores
// below also round each separate operation to binary32 on portable targets.
// libm, FP environment, errno/FPSR and interposition are not rolled back.
namespace reloaded::dsp::experimental::macgate {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(sizeof(std::int64_t) == 8);
constexpr std::size_t blockSize = 32;

inline float fromWord(std::uint32_t w) noexcept {
    float x; std::memcpy(&x, &w, sizeof(x)); return x;
}
inline std::uint32_t word(float x) noexcept {
    std::uint32_t w; std::memcpy(&w, &x, sizeof(w)); return w;
}

struct Smoother {
    float sampleRate, milliseconds;
    float current, target, remaining;
};
struct State {
    float sampleRate, releaseScale;
    float meanMeterA, meanMeterB, meanCoefficientA, meanCoefficientB;
    float meanMillisecondsA, meanMillisecondsB, meanHistoryA, meanHistoryB;
    float threshold, slope, rawGain;
    Smoother thresholdSmoother, slopeSmoother;
    std::int64_t releaseSamples;
    std::uint32_t flags;
    float thresholdScale, thresholdOffset;
    float meterMinimum, meterSampleRate;
    std::uint32_t meterElapsed, meterHoldSamples;
    float meterHoldSeconds, meterReset;
    // OWN validity tags, not source fields or a reconstructed object header.
    std::uint32_t seeded, prepared;
};
static_assert(std::is_trivially_copyable_v<State>);
static_assert(std::is_trivially_copyable_v<Smoother>);

// These raw control-record words are exposed for construction identity only.
// They do not assert a descriptor/default contract or deliver a model event.
struct ObservedControlSeed {
    std::array<std::uint32_t, 4> recordWords;
    float target, current, increment;
    std::uint32_t mode, dirty, remaining;
};
inline ObservedControlSeed observedControlSeed() noexcept {
    return {{{0x3dcccccdu, 0u, 0x3f800000u, 0x3f800000u}},
            fromWord(0x3dcccccdu), fromWord(0x3dcccccdu), 0.f, 0u, 1u, 0u};
}

namespace detail {
constexpr std::uint32_t seedTag = 0x4d474154u;
constexpr std::uint32_t prepareTag = 0x50524550u;
inline bool finite(float x) noexcept { return (word(x) & 0x7f800000u) != 0x7f800000u; }
inline float add(float a, float b) noexcept { volatile float x = a + b; return x; }
inline float sub(float a, float b) noexcept { volatile float x = a - b; return x; }
inline float mul(float a, float b) noexcept { volatile float x = a * b; return x; }
inline float div(float a, float b) noexcept { volatile float x = a / b; return x; }
inline float epsilon() noexcept { return fromWord(0x3727c5acu); }
inline bool rate(float x) noexcept { return finite(x) && x >= 8000.f && x <= 96000.f; }
inline float maxZero(float x) noexcept { return x > 0.f ? x : 0.f; }
inline float unit(float x) noexcept { return maxZero(x < 1.f ? x : 1.f); }
template<class T> inline T copy(const T& x) noexcept {
    T y; std::memcpy(&y, &x, sizeof(y)); return y;
}
template<class T> inline void commit(T& to, const T& from) noexcept {
    std::memcpy(&to, &from, sizeof(to));
}
struct Span { std::uintptr_t begin, end; };
inline bool span(const void* p, std::size_t bytes, Span& s) noexcept {
    const auto begin = reinterpret_cast<std::uintptr_t>(p);
    if (begin == 0 || begin > UINTPTR_MAX - bytes) return false;
    s = {begin, begin + bytes}; return true;
}
inline bool overlaps(Span a, Span b) noexcept { return a.begin < b.end && b.begin < a.end; }
inline bool buffer(const float* p, Span& s) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p) & (alignof(float) - 1u))
        && span(p, blockSize * sizeof(float), s);
}
inline bool finiteBlock(const float* p) noexcept {
    // OWN bounded-domain extension: doubling and squaring cannot overflow.
    for (std::size_t i = 0; i < blockSize; ++i)
        if (!finite(p[i]) || std::fabs(p[i]) > 0x1p60f) return false;
    return true;
}

// Same explicit OWN floor/remainder32/half16/round-away semantic contract
// used by RecoveredMacGainControls. The Gate's numeric stub1ed3d28 has not
// acquired a selected-CF name merely from the separate logf/expf import join.
inline bool scheduledRemaining(float fs, float milliseconds, float& out) noexcept {
    if (!finite(fs) || !finite(milliseconds)) return false;
    const float scaled = mul(fs, fromWord(0x3a83126fu));
    const float samples = mul(scaled, milliseconds);
    if (!finite(scaled) || !finite(samples)) return false;
    const float whole = std::floor(samples);
    const float remainder = std::fmod(whole, 32.f);
    const float upper = add(whole, 32.f);
    const float selected = remainder < 16.f ? whole : upper;
    const float remaining = std::round(sub(selected, remainder));
    if (!finite(remaining)) return false;
    out = remaining; return true;
}

inline float piecewise(float x, float low, float middle, float high) noexcept {
    const float split = fromWord(0x3f333333u);
    const bool upper = x > split;
    const float x0 = upper ? split : 0.f, x1 = upper ? 1.f : split;
    const float y0 = upper ? middle : low, y1 = upper ? high : middle;
    const float dx = sub(x1, x0), dy = sub(y1, y0), offset = sub(x, x0);
    // 172e9f0/9f4/9f8 and172ea5c/a60/a64: multiply BEFORE divide.
    return add(div(mul(dy, offset), dx), y0);
}
inline float coefficientArgument(float milliseconds, float fs) noexcept {
    return div(-1.f, mul(milliseconds, mul(fs, fromWord(0x3a83126fu))));
}
inline float detectorPower(float doubled) noexcept { return std::fma(doubled, doubled, 1.f); }
inline float mean(float detected, float previous, float coefficient) noexcept {
    return std::fma(coefficient, sub(previous, detected), detected);
}
inline float exponentArgument(float logarithmA, float logarithmB,
                              float threshold, float slope) noexcept {
    const float difference = sub(logarithmA, threshold);
    return mul(std::fma(logarithmB, fromWord(0xbf4ccccdu), difference), slope);
}
inline float releaseShape(float ratio) noexcept {
    if (ratio < fromWord(0x3f75c28fu)) return mul(ratio, fromWord(0x3f6b851fu));
    if (ratio >= 1.f) return 1.f;
    return std::fma(ratio, fromWord(0x403ae142u), fromWord(0xbff5c284u));
}
inline float releaseOutput(float shape, float numerator) noexcept {
    // FNMADD(shape,numerator,-1), then FMAXNM(+0). Negating the fused
    // product-plus-minus-one preserves its single rounding; clamp selects+0.
    return maxZero(-std::fma(shape, numerator, -1.f));
}

inline bool renderSmoother(std::array<float, blockSize>& out, Smoother& s) noexcept {
    if (!finite(s.current) || !finite(s.target) || !finite(s.remaining)
        || s.remaining < 0.f) return false;
    const float difference = sub(s.target, s.current);
    if (!finite(difference)) return false;
    if (std::fabs(difference) > epsilon() && s.remaining > 0.f) {
        const float scaled = mul(difference, 32.f);
        const float blockDelta = div(scaled, s.remaining);
        const float endpoint = add(s.current, blockDelta);
        const float remaining = maxZero(sub(s.remaining, 32.f));
        if (!finite(scaled) || !finite(blockDelta) || !finite(endpoint)
            || !finite(remaining)) return false;
        out[0] = s.current;
        for (std::size_t i = 1; i < blockSize; ++i) {
            out[i] = std::fma(blockDelta, .03125f, out[i-1]);
            if (!finite(out[i])) return false;
        }
        s.current = endpoint; s.remaining = remaining;
    } else {
        out.fill(s.target); s.current = s.target; s.remaining = 0.f;
    }
    return true;
}
inline bool processState(const State& s) noexcept {
    return s.seeded == seedTag && s.prepared == prepareTag && rate(s.sampleRate)
        && finite(s.releaseScale) && s.releaseScale > 0.f
        && finite(s.meanCoefficientA) && s.meanCoefficientA >= 0.f && s.meanCoefficientA <= 1.f
        && finite(s.meanCoefficientB) && s.meanCoefficientB >= 0.f && s.meanCoefficientB <= 1.f
        && finite(s.meanHistoryA) && s.meanHistoryA >= 0.f
        && finite(s.meanHistoryB) && s.meanHistoryB >= 0.f
        && finite(s.meterMinimum) && s.meterMinimum >= 0.f && s.meterMinimum <= 1.f
        && finite(s.meterReset) && s.meterReset >= 0.f && s.meterReset <= 1.f
        && s.releaseSamples >= 0 && s.releaseSamples < INT64_MAX;
}
inline bool renderGains(std::array<float, blockSize>& samples, State& s) noexcept {
    if (!processState(s) || !finiteBlock(samples.data())) return false;
    std::array<float, blockSize> slopes, thresholds;
    if (!renderSmoother(slopes, s.slopeSmoother)
        || !renderSmoother(thresholds, s.thresholdSmoother)) return false;
    float previousA = s.meanHistoryA, previousB = s.meanHistoryB, raw = 0.f;
    for (std::size_t i = 0; i < blockSize; ++i) {
        const float doubled = add(samples[i], samples[i]);
        const float power = detectorPower(doubled);
        if (!finite(power) || !(power > 0.f)) return false;
        const float detected = std::log(power); // selected static import_logf
        const float a = mean(detected, previousA, s.meanCoefficientA);
        const float b = mean(detected, previousB, s.meanCoefficientB);
        const float argA = add(a, fromWord(0x2edbe6ffu));
        const float argB = add(b, fromWord(0x2edbe6ffu));
        if (!finite(detected) || !finite(a) || !finite(b)
            || !finite(argA) || !(argA > 0.f) || !finite(argB) || !(argB > 0.f)) return false;
        const float logA = std::log(argA), logB = std::log(argB);
        const float exponent = exponentArgument(logA, logB, thresholds[i], slopes[i]);
        const float candidate = std::exp(exponent); // selected static import_expf
        if (!finite(logA) || !finite(logB) || !finite(exponent) || !finite(candidate)) return false;
        raw = unit(candidate);
        float result;
        if (raw <= fromWord(0x3f7d70a4u)) {
            const auto negativeCounter = -s.releaseSamples; // INT64_MIN excluded above
            const float releaseExponent = mul(s.releaseScale, float(negativeCounter));
            const float release = std::exp(releaseExponent);
            const float numerator = sub(1.f, raw);
            const float denominator0 = sub(1.f, release);
            const float denominator = denominator0 > fromWord(0x3c23d70au)
                                    ? denominator0 : fromWord(0x3c23d70au);
            const float ratio = div(numerator, denominator);
            const float shape = releaseShape(ratio);
            if (!finite(releaseExponent) || !finite(release) || !finite(ratio) || !finite(shape)) return false;
            const auto cap = std::int64_t(std::floor(s.sampleRate));
            const auto next = s.releaseSamples + 1; // INT64_MAX excluded above
            s.releaseSamples = next >= cap ? cap : next;
            result = releaseOutput(shape, numerator);
        } else {
            s.releaseSamples = 1; result = raw;
        }
        if (!finite(result)) return false;
        samples[i] = result; previousA = a; previousB = b;
        if (s.meterMinimum <= raw) {
            ++s.meterElapsed; // intentional defined uint32 wrap, as ADD W
            if (s.meterElapsed >= s.meterHoldSamples) {
                s.meterMinimum = s.meterReset; s.meterElapsed = 0;
            }
        } else {
            s.meterMinimum = raw; s.meterElapsed = 0;
        }
    }
    s.meanHistoryA = s.meanMeterA = previousA;
    s.meanHistoryB = s.meanMeterB = previousB;
    s.rawGain = raw; return true;
}
} // namespace detail

// Fresh OWN semantic storage only. Immediate numerical construction words,
// not a cold host lifecycle or a zero-backed commercial-allocation claim.
inline void seed(State& s) noexcept {
    std::memset(&s, 0, sizeof(s));
    s.sampleRate = 48000.f; s.releaseScale = fromWord(0x3a83126fu);
    s.meanCoefficientA = fromWord(0x3f7f81b4u); s.meanCoefficientB = fromWord(0x3f7f78f5u);
    s.meanMillisecondsA = fromWord(0x412ccccdu); s.meanMillisecondsB = fromWord(0x4121999au);
    s.threshold = fromWord(0xc02a889cu); s.slope = 3.5f; s.rawGain = 1.f;
    s.thresholdSmoother = {48000.f, 10.f, fromWord(0x3e2e147bu),
                           fromWord(0xc02a889cu), 480.f};
    s.slopeSmoother = {48000.f, 10.f, 3.f, 3.5f, 480.f};
    s.releaseSamples = 48000;
    s.thresholdScale = fromWord(0x3d16cb94u); s.thresholdOffset = fromWord(0x3e8faee8u);
    s.meterMinimum = 1.f; s.meterSampleRate = 48000.f;
    s.meterHoldSamples = 48000; s.meterHoldSeconds = 1.f; s.meterReset = 1.f;
    s.seeded = detail::seedTag;
}

// Numerical SNAP only: write precisely the represented known prepare fields.
// Preserve meanMeterB/rawGain/elapsed/minimum/flags, both ms fields, logical
// values, and selected old target bits. No implicit callback/force/tick.
// OWN admission domains are explicit and failure preserves all State bytes.
inline bool prepare(State& s, float fs) noexcept {
    if (s.seeded != detail::seedTag || !detail::rate(fs)
        || !detail::finite(s.meanMillisecondsA) || s.meanMillisecondsA < .1f || s.meanMillisecondsA > 1000.f
        || !detail::finite(s.meanMillisecondsB) || s.meanMillisecondsB < .1f || s.meanMillisecondsB > 1000.f
        || !detail::finite(s.meterHoldSeconds) || s.meterHoldSeconds < 0.f || s.meterHoldSeconds > 60.f
        || !detail::finite(s.slope) || !detail::finite(s.threshold)
        || !detail::finite(s.slopeSmoother.target) || !detail::finite(s.thresholdSmoother.target)) return false;
    auto staged = detail::copy(s);
    const float argA = detail::coefficientArgument(s.meanMillisecondsA, fs);
    const float argB = detail::coefficientArgument(s.meanMillisecondsB, fs);
    const float coefficientA = std::exp(argA), coefficientB = std::exp(argB);
    const float scale = detail::div(48.f, fs);
    const float slopeDifference = detail::sub(s.slopeSmoother.target, s.slope);
    const float thresholdDifference = detail::sub(s.thresholdSmoother.target, s.threshold);
    const float hold = std::round(detail::mul(s.meterHoldSeconds, fs));
    if (!detail::finite(argA) || !detail::finite(argB) || !detail::finite(coefficientA)
        || !detail::finite(coefficientB) || !detail::finite(scale)
        || !detail::finite(slopeDifference) || !detail::finite(thresholdDifference)
        || !detail::finite(hold) || hold < 0.f || double(hold) > double(UINT32_MAX)) return false;
    staged.sampleRate = fs; staged.releaseSamples = std::int64_t(std::int32_t(std::round(fs)));
    staged.releaseScale = scale; staged.meanCoefficientA = coefficientA; staged.meanCoefficientB = coefficientB;
    staged.meanMeterA = 0.f; staged.meanHistoryA = staged.meanHistoryB = 0.f;
    if (std::fabs(slopeDifference) > detail::epsilon()) staged.slopeSmoother.target = s.slope;
    if (std::fabs(thresholdDifference) > detail::epsilon()) staged.thresholdSmoother.target = s.threshold;
    staged.slopeSmoother.sampleRate = staged.thresholdSmoother.sampleRate = fs;
    staged.slopeSmoother.current = staged.slopeSmoother.target; staged.slopeSmoother.remaining = 0.f;
    staged.thresholdSmoother.current = staged.thresholdSmoother.target; staged.thresholdSmoother.remaining = 0.f;
    staged.meterSampleRate = fs; staged.meterHoldSamples = std::uint32_t(hold);
    staged.prepared = detail::prepareTag;
    detail::commit(s, staged); return true;
}

// Duplicate compares OLD TARGET; it does not inspect current/countdown/timing.
// Only an actual update inspects timing. Negative finite timing is retained as
// a scheduler contract; process32 separately requires nonnegative remaining.
inline bool setTarget(Smoother& s, float target) noexcept {
    if (!detail::finite(target) || !detail::finite(s.target)) return false;
    const float difference = detail::sub(s.target, target);
    if (!detail::finite(difference)) return false;
    if (!(std::fabs(difference) > detail::epsilon())) return true;
    float remaining;
    if (!detail::scheduledRemaining(s.sampleRate, s.milliseconds, remaining)) return false;
    s.target = target; s.remaining = remaining; return true;
}

// Explicit numerical callback only. [0,1]/finite is OWN admission, not a
// recovered source clamp. No endpoint shortcut: at x=1 the selected operation
// order returns dB wordc1200002. Any rejected derivative preserves all bytes.
inline bool setThresholdNormalized(State& s, float x) noexcept {
    if (s.seeded != detail::seedTag || !detail::finite(x) || x < 0.f || x > 1.f
        || !detail::finite(s.thresholdScale) || !detail::finite(s.thresholdOffset)) return false;
    auto staged = detail::copy(s);
    const float slope = detail::piecewise(x, 3.5f, fromWord(0x408c360bu), 6.f);
    const float db = detail::piecewise(x, -90.f, -40.f, -10.f);
    const float threshold = std::fma(s.thresholdScale, db, s.thresholdOffset);
    if (!detail::finite(slope) || !detail::finite(db) || !detail::finite(threshold)
        || !setTarget(staged.slopeSmoother, slope)
        || !setTarget(staged.thresholdSmoother, threshold)) return false;
    staged.slope = slope; staged.threshold = threshold;
    detail::commit(s, staged); return true;
}

// Exactly32, atomic OWN finite/bounded extension. State and sample span must
// be initialized, accessible and disjoint; integer span guards do not prove
// VM validity. Scratch and staged state are stack-local. False leaves both
// caller State and samples unchanged; no claim about floating-point flags.
inline bool renderGains32(float* detectorInOut, State& s) noexcept {
    detail::Span samples, state;
    if (!detail::buffer(detectorInOut, samples) || !detail::span(&s, sizeof(s), state)
        || detail::overlaps(samples, state)) return false;
    std::array<float, blockSize> stagedSamples;
    std::memcpy(stagedSamples.data(), detectorInOut, sizeof(stagedSamples));
    auto staged = detail::copy(s);
    if (!detail::renderGains(stagedSamples, staged)) return false;
    detail::commit(s, staged); std::memcpy(detectorInOut, stagedSamples.data(), sizeof(stagedSamples));
    return true;
}
inline bool renderSmoother32(float* gains, Smoother& s) noexcept {
    detail::Span output, state;
    if (!detail::buffer(gains, output) || !detail::span(&s, sizeof(s), state)
        || detail::overlaps(output, state)) return false;
    std::array<float, blockSize> stagedSamples;
    auto staged = detail::copy(s);
    if (!detail::renderSmoother(stagedSamples, staged)) return false;
    detail::commit(s, staged); std::memcpy(gains, stagedSamples.data(), sizeof(stagedSamples));
    return true;
}

// Input0 audio, input1 detector as in the selected inner block. Graph binding
// is external. Buffers may be identical or disjoint, never partially overlap;
// either must be disjoint from State. No allocation/callback/clock/device.
inline bool process32(float* audio, const float* detector, State& s) noexcept {
    detail::Span a, d, state;
    if (!detail::buffer(audio, a) || !detail::buffer(detector, d)
        || !detail::span(&s, sizeof(s), state) || detail::overlaps(a, state)
        || detail::overlaps(d, state) || (audio != detector && detail::overlaps(a, d))) return false;
    std::array<float, blockSize> output, gains;
    std::memcpy(output.data(), audio, sizeof(output)); std::memcpy(gains.data(), detector, sizeof(gains));
    if (!detail::finiteBlock(output.data())) return false;
    auto staged = detail::copy(s);
    if (!detail::renderGains(gains, staged)) return false;
    for (std::size_t i = 0; i < blockSize; ++i) {
        output[i] = detail::mul(output[i], gains[i]);
        if (!detail::finite(output[i])) return false;
    }
    detail::commit(s, staged); std::memcpy(audio, output.data(), sizeof(output)); return true;
}
} // namespace reloaded::dsp::experimental::macgate
