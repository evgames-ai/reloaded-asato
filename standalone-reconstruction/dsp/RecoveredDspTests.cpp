#include "RecoveredGain.hpp"
#include "RecoveredGainMonoCore.hpp"
#include "RecoveredEqLeaf.hpp"
#include "RecoveredRingDelay.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <complex>
#include <cstring>
#include <iostream>
#include <limits>

namespace {
int assertions = 0;
int failures = 0;

void check(bool condition, const char* label) {
    ++assertions;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

std::uint32_t bits(float v) {
    std::uint32_t result;
    std::memcpy(&result, &v, sizeof(result));
    return result;
}

void testGain() {
    using namespace reloaded::dsp;
    std::array<float, 34> guarded;
    guarded.fill(1.0f);
    guarded.front() = 123.0f;
    guarded.back() = 456.0f;
    GainState state { 1.0f, 0.5f, 64.0f };
    processGainBlock32(guarded.data() + 1, state);
    for (unsigned n = 0; n < 32; ++n)
        check(guarded[n + 1] == 1.0f - float(n) / 128.0f,
              "analytical two-block downward ramp, block one");
    check(state.current == 0.75f && state.remainingSamples == 32.0f,
          "halfway state after first block");
    check(guarded.front() == 123.0f && guarded.back() == 456.0f,
          "exactly 32 samples touched");
    std::array<float, 32> gains;
    renderGainBlock32(gains.data(), state);
    for (unsigned n = 0; n < 32; ++n)
        check(gains[n] == 0.75f - float(n) / 128.0f,
              "analytical two-block downward ramp, block two");
    check(state.current == 0.5f && state.remainingSamples == 0.0f,
          "endpoint reached after two blocks");
    renderGainBlock32(gains.data(), state);
    for (float g : gains) check(g == 0.5f, "constant block after ramp");

    // Remaining < block size must overshoot: no min(remaining, 32) in source.
    state = { 1.0f, 2.0f, 16.0f };
    renderGainBlock32(gains.data(), state);
    for (unsigned n = 0; n < 32; ++n)
        check(gains[n] == 1.0f + float(n) / 16.0f,
              "short ramp preserves original block overshoot");
    check(state.current == 3.0f && state.remainingSamples == 0.0f,
          "short ramp stores overshooting endpoint");
    renderGainBlock32(gains.data(), state);
    for (float g : gains) check(g == 2.0f, "post-overshoot snap to target");

    constexpr float epsilon = 0x1.4f8b58p-17f;
    check(bits(epsilon) == 0x3727c5acu, "epsilon is exact PE bit pattern");
    state = { 0.0f, epsilon, 64.0f };
    renderGainBlock32(gains.data(), state);
    for (float g : gains) check(bits(g) == bits(epsilon), "epsilon equality snaps");
    check(state.remainingSamples == 0.0f, "epsilon snap clears countdown");
    state = { 0.0f, std::nextafter(epsilon, 1.0f), 64.0f };
    renderGainBlock32(gains.data(), state);
    check(gains.front() == 0.0f && state.remainingSamples == 32.0f,
          "smallest value above epsilon enters ramp");

    for (float remaining : { 0.0f, -0.0f, -32.0f }) {
        state = { 1.0f, -0.5f, remaining };
        gains.fill(2.0f);
        processGainBlock32(gains.data(), state);
        for (float v : gains) check(v == -1.0f, "nonpositive countdown uses target");
        check(state.current == -0.5f && state.remainingSamples == 0.0f,
              "snap state for nonpositive countdown");
    }
    state = { std::numeric_limits<float>::quiet_NaN(), 0.5f, 32.0f };
    renderGainBlock32(gains.data(), state);
    check(gains.front() == 0.5f && state.current == 0.5f,
          "unordered delta takes constant branch");
    state = { 0.0f, 1.0f, std::numeric_limits<float>::quiet_NaN() };
    renderGainBlock32(gains.data(), state);
    check(gains.front() == 0.0f && std::isnan(gains[1]) &&
              std::isnan(state.current) && state.remainingSamples == 0.0f,
          "unordered countdown follows source JB and fmaxf");
}

void testRingDelay() {
    using namespace reloaded::dsp;
    // Compare to the definition of integer delay on an unbounded time axis,
    // rather than restating circular-buffer indexing in the test oracle.
    for (const unsigned delay : { 0u, 1u, 31u, 32u, 33u, 64u, 127u, 128u, 255u }) {
        RingDelay128State state;
        state.delaySamples = delay;
        std::array<float, 32> block;
        const auto effectiveDelay = delay % 128u;
        for (unsigned blockIndex = 0; blockIndex < 10; ++blockIndex) {
            for (unsigned i = 0; i < 32; ++i)
                block[i] = float(blockIndex * 32u + i + 1u);
            processRingDelayBlock32(block.data(), state);
            for (unsigned i = 0; i < 32; ++i) {
                const auto time = blockIndex * 32u + i;
                const float expected = time < effectiveDelay ? 0.0f
                    : float(time - effectiveDelay + 1u);
                check(block[i] == expected, "integer-delay definition across wraps");
            }
            check(state.writeIndex == ((blockIndex + 1u) * 32u) % 128u,
                  "write index wraps every 128 samples");
        }
    }
    RingDelay128State state;
    std::array<std::uint32_t, 32> payloads;
    std::array<float, 32> block;
    for (unsigned i = 0; i < 32; ++i) payloads[i] = 0x7fc00000u + i;
    std::memcpy(block.data(), payloads.data(), sizeof(block));
    processRingDelayBlock32(block.data(), state);
    for (unsigned i = 0; i < 32; ++i)
        check(bits(block[i]) == payloads[i], "zero delay preserves NaN payload bits");
}

void testGainTargetsAndCore() {
    using namespace reloaded::dsp;
    // Counts are independent results of sample duration rounded to the 32-frame
    // grid; these values exercise both sides of the half-block tie.
    for (const auto& entry : std::array<std::array<float, 3>, 7> {{
             {{ 48000.0f, 20.0f, 960.0f }}, {{ 44100.0f, 20.0f, 896.0f }},
             {{ 44100.0f, 100.0f, 4416.0f }}, {{ 96000.0f, 20.0f, 1920.0f }},
             {{ 750.0f, 20.0f, 0.0f }}, {{ 800.0f, 20.0f, 32.0f }},
             {{ 850.0f, 20.0f, 32.0f }} }}) {
        GainState state { 0.25f, 0.5f, 17.0f };
        check(setGainTarget(state, { entry[0], entry[1] }, 1.0f), "new target accepted");
        check(state.remainingSamples == entry[2], "duration rounds to nearest 32 frames");
        check(state.current == 0.25f && state.target == 1.0f,
              "setter changes target without jumping current");
    }
    GainState state { 1.0f, 0.0f, 17.0f };
    const GainTiming timing { 48000.0f, 20.0f };
    constexpr float epsilon = 0x1.4f8b58p-17f;
    check(!setGainTarget(state, timing, epsilon), "epsilon update rejected");
    check(state.target == 0.0f && state.current == 1.0f && state.remainingSamples == 17.0f,
          "rejected target preserves entire smoother state");
    check(!setGainTarget(state, timing, std::numeric_limits<float>::quiet_NaN()),
          "unordered target difference rejected");
    check(setGainTarget(state, timing, std::nextafter(epsilon, 1.0f)),
          "target just above epsilon accepted");
    const float acceptedTarget = state.target;
    resetGainToTarget(state);
    check(state.current == acceptedTarget && state.remainingSamples == 0.0f,
          "reset snaps to pending target");

    GainMonoCore core;
    check(core.magnitudeTiming().sampleRate == 48000.0f &&
              core.magnitudeTiming().smoothingMilliseconds == 20.0f &&
              core.polarityTiming().smoothingMilliseconds == 100.0f,
          "constructor's independent magnitude/polarity timing");
    core.prepare(48000.0f, 0.0f, 0.0f);
    std::array<float, 32> block;
    block.fill(2.0f);
    core.processBlock32(block.data());
    for (float s : block) check(s == 2.0f, "prepared zero dB passes at unity");
    check(core.magnitudeState().remainingSamples == 0.0f &&
              core.polarityState().remainingSamples == 0.0f,
          "prepare has no startup transition");
    core.setDecibels(20.0f);
    core.setPolarityControl(0.5f);
    check(core.magnitudeState().target == 10.0f &&
              core.magnitudeState().remainingSamples == 960.0f,
          "20 dB callback requests magnitude ten over 20 ms");
    check(core.polarityState().target == -1.0f &&
              core.polarityState().remainingSamples == 4800.0f,
          "polarity half-away rounding requests inversion over 100 ms");
    for (unsigned i = 0; i < 150; ++i) {
        block.fill(1.0f);
        core.processBlock32(block.data());
    }
    block.fill(1.0f);
    core.processBlock32(block.data());
    for (float s : block) check(s == -10.0f, "completed level and polarity transitions");
    core.prepare(44100.0f, 0.0f, 0.49f);
    check(core.polarityState().target == 1.0f &&
              core.magnitudeTiming().sampleRate == 44100.0f,
          "sample-rate preparation and below-half polarity control");
}

void testEqLeaf() {
    using namespace reloaded::dsp;
    EqCascade11State state;
    std::array<float, 6> left { 99.0f, 1.0f, 2.0f, -3.0f, 4.0f, 88.0f };
    std::array<float, 6> right { 77.0f, -1.0f, -2.0f, 3.0f, -4.0f, 66.0f };
    processEqCascadeChunk4(left.data() + 1, right.data() + 1, state);
    check(left == std::array<float, 6> { 99.0f, 1.0f, 2.0f, -3.0f, 4.0f, 88.0f },
          "identity EQ cascade and exact left chunk boundary");
    check(right == std::array<float, 6> { 77.0f, -1.0f, -2.0f, 3.0f, -4.0f, 66.0f },
          "identity EQ cascade and exact right chunk boundary");

    // With one one-pole stage, the analytical impulse response is 2^-n.
    state = {};
    state.coefficients[0] = { 1.0f, 0.0f, 0.0f, -0.5f, 0.0f };
    std::array<float, 4> l {}, r {};
    for (unsigned chunk = 0; chunk < 12; ++chunk) {
        l.fill(0.0f); r.fill(0.0f);
        if (chunk == 0) l[0] = 1.0f;
        processEqCascadeChunk4(l.data(), r.data(), state);
        for (unsigned i = 0; i < 4; ++i) {
            check(l[i] == std::ldexp(1.0f, -int(chunk * 4u + i)),
                  "analytical IIR decay survives chunk boundaries");
            check(r[i] == 0.0f, "EQ delay state is independent per channel");
        }
    }

    state = {};
    for (auto& coefficients : state.coefficients) coefficients.b0 = 0.5f;
    l.fill(1.0f); r.fill(2.0f);
    processEqCascadeChunk4(l.data(), r.data(), state);
    for (unsigned i = 0; i < 4; ++i) {
        check(l[i] == 1.0f / 2048.0f && r[i] == 1.0f / 1024.0f,
              "all eleven stages execute in the actual cascade");
    }

    state = {};
    state.coefficients[0].b0 = 2.0f;
    state.channels[0][0].wet = { 0.0f, 1.0f, 4.0f };
    state.channels[0][0].dry = { 1.0f, 0.0f, 4.0f };
    l.fill(1.0f); r.fill(1.0f);
    processEqCascadeChunk4(l.data(), r.data(), state);
    for (unsigned i = 0; i < 4; ++i) {
        check(l[i] == 1.0f + float(i + 1u) * 0.25f,
              "EQ wet/dry advances before the first mixed sample");
        check(r[i] == 2.0f, "wet/dry smoothing is not shared between channels");
    }
    check(state.channels[0][0].wet.remainingSamples == 0.0f &&
              state.channels[0][0].dry.remainingSamples == 0.0f,
          "EQ wet/dry per-sample countdown reaches zero");

    state = {};
    state.channels[0][0].wet = { 0.0f, 1.0f, 0.0f };
    state.channels[0][0].dry = { 0.0f, 0.0f, 0.0f };
    l.fill(1.0f); r.fill(1.0f);
    processEqCascadeChunk4(l.data(), r.data(), state);
    for (float sample : l)
        check(sample == 0.0f, "EQ exhausted smoother preserves current rather than snapping");

    // Test the generator against filter invariants, not another copy of its
    // coefficient formula: unity at DC/Nyquist and requested center amplitude.
    for (const float gain : { 0.25f, 1.0f, 4.0f }) {
        const auto c = makeEqType4Coefficients(12000.0f, 0.5f, gain);
        const auto response = [&c](double omega) {
            const auto z = std::polar(1.0, -omega);
            return std::abs((double(c.b0) + double(c.b1) * z + double(c.b2) * z * z) /
                            (1.0 + double(c.a1) * z + double(c.a2) * z * z));
        };
        constexpr double pi = 3.14159265358979323846;
        check(std::abs(response(0.0) - 1.0) < 1.0e-6, "type4 DC response is unity");
        check(std::abs(response(pi) - 1.0) < 1.0e-6, "type4 Nyquist response is unity");
        check(std::abs(response(pi / 2) - gain) < 1.0e-6,
              "type4 center response equals requested amplitude ratio");
    }
}
} // namespace

int main() {
    testGain();
    testRingDelay();
    testGainTargetsAndCore();
    testEqLeaf();
    std::cout << "{\"assertions\":" << assertions << ",\"failures\":" << failures
              << ",\"original_executed\":false,\"scope\":\"analytical kernel tests\"}\n";
    return failures == 0 ? 0 : 1;
}
