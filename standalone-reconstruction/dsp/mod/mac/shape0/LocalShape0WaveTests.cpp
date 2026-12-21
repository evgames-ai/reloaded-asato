#include "LocalShape0Wave.hpp"

#include <cfenv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

namespace lw = reloaded::dsp::mod::local_wave;

namespace {

static_assert(sizeof(float) == sizeof(std::uint32_t));
static_assert(std::numeric_limits<float>::is_iec559);
static_assert(std::numeric_limits<float>::radix == 2);
static_assert(std::numeric_limits<float>::digits == 24);
static_assert(std::numeric_limits<float>::max_exponent == 128);

struct WaveVector {
    std::uint32_t source;
    std::uint32_t offset;
    std::uint32_t initialPhase;
    std::uint32_t initialPrevious;
    std::int32_t initialWrap;
    std::uint32_t warp;
    std::uint32_t split;
    std::uint8_t invert;
    std::uint32_t callbackReturn;
    std::uint32_t expectedPhase;
    std::uint32_t expectedPrevious;
    std::int32_t expectedWrap;
    std::uint32_t expectedWarped;
    std::uint32_t expectedSplit;
    std::uint32_t expectedAngle;
    std::uint32_t expectedOutput;
};
struct TraceRange {
    std::size_t begin;
    std::size_t count;
};

// This file does not derive expected values by calling any modeled helper.
// Root freezes this include using the independent Fraction generator first.
#include "WaveVectors.inc"

template <class T, std::size_t N>
constexpr std::size_t countOf(const T (&)[N]) noexcept
{
    return N;
}

std::uint64_t checks = 0;
std::uint64_t failures = 0;
std::size_t currentRow = 0;
const char* currentFamily = "environment";

float fromBits(std::uint32_t word) noexcept
{
    float result;
    std::memcpy(&result, &word, sizeof(result));
    return result;
}

std::uint32_t toBits(float scalar) noexcept
{
    std::uint32_t word;
    std::memcpy(&word, &scalar, sizeof(word));
    return word;
}

void expectWord(std::uint32_t actual, std::uint32_t expected, const char* label)
{
    ++checks;
    if (actual == expected)
        return;
    ++failures;
    if (failures <= 24)
        std::fprintf(stderr, "%s[%zu] %s expected=%08x actual=%08x\n",
                     currentFamily, currentRow, label,
                     static_cast<unsigned>(expected), static_cast<unsigned>(actual));
}

void expectBits(float actual, std::uint32_t expected, const char* label)
{
    expectWord(toBits(actual), expected, label);
}

void expectInt(std::int32_t actual, std::int32_t expected, const char* label)
{
    ++checks;
    if (actual == expected)
        return;
    ++failures;
    if (failures <= 24)
        std::fprintf(stderr, "%s[%zu] %s expected=%d actual=%d\n",
                     currentFamily, currentRow, label,
                     static_cast<int>(expected), static_cast<int>(actual));
}

void expectCondition(bool condition, const char* label)
{
    ++checks;
    if (condition)
        return;
    ++failures;
    if (failures <= 24)
        std::fprintf(stderr, "%s[%zu] %s failed\n", currentFamily, currentRow, label);
}

#if defined(__aarch64__) || defined(__arm64__)
constexpr bool isArm64 = true;
std::uint64_t readFPCR() noexcept
{
    std::uint64_t value;
    __asm__ volatile("mrs %0, fpcr" : "=r"(value));
    return value;
}
#else
constexpr bool isArm64 = false;
std::uint64_t readFPCR() noexcept
{
    return std::numeric_limits<std::uint64_t>::max();
}
#endif

lw::PhaseHistory initialHistory(const WaveVector& row) noexcept
{
    return {fromBits(row.initialPhase), fromBits(row.initialPrevious), row.initialWrap};
}

lw::Parameters parameters(const WaveVector& row) noexcept
{
    return {fromBits(row.offset), fromBits(row.warp), fromBits(row.split), row.invert};
}

void checkHistory(const lw::PhaseHistory& state, const WaveVector& row)
{
    expectBits(state.phase, row.expectedPhase, "history.phase");
    expectBits(state.previous, row.expectedPrevious, "history.previous");
    expectInt(state.wrap, row.expectedWrap, "history.wrap");
}

struct SpyState {
    lw::PhaseHistory* history = nullptr;
    lw::Parameters* mutateParameters = nullptr;
    std::uint32_t returnWord = 0;
    std::uint32_t seenArgument = 0;
    std::uint32_t phaseAtCall = 0;
    std::uint32_t previousAtCall = 0;
    std::int32_t wrapAtCall = 0;
    unsigned calls = 0;
};
SpyState spy;

float suppliedSine(float angle) noexcept
{
    ++spy.calls;
    spy.seenArgument = toBits(angle);
    if (spy.history != nullptr) {
        spy.phaseAtCall = toBits(spy.history->phase);
        spy.previousAtCall = toBits(spy.history->previous);
        spy.wrapAtCall = spy.history->wrap;
    }
    if (spy.mutateParameters != nullptr)
        spy.mutateParameters->invert = 255;
    return fromBits(spy.returnWord);
}

void checkStages(const WaveVector& row)
{
    auto state = initialHistory(row);
    const float normalized = lw::normalizePhase(fromBits(row.source), fromBits(row.offset), state);
    expectBits(normalized, row.expectedPhase, "normalize.return");
    checkHistory(state, row);

    // Frozen inputs isolate each stage from errors in the preceding helper.
    const float warped = lw::warpPhase(fromBits(row.expectedPhase), fromBits(row.warp));
    expectBits(warped, row.expectedWarped, "warp.direct");
    const float split = lw::splitPhase(fromBits(row.expectedWarped), fromBits(row.split));
    expectBits(split, row.expectedSplit, "split.direct");
}

void checkComposition(const WaveVector& row, lw::PhaseHistory& state)
{
    const auto params = parameters(row);
    spy = {};
    spy.history = &state;
    spy.returnWord = row.callbackReturn;
    const float output = lw::sampleWithSine(fromBits(row.source), params, state, suppliedSine);
    expectCondition(spy.calls == 1, "callback exactly once");
    expectWord(spy.seenArgument, row.expectedAngle, "callback exact supplied angle");
    expectWord(spy.phaseAtCall, row.expectedPhase, "phase committed before callback");
    expectWord(spy.previousAtCall, row.expectedPrevious, "previous committed before callback");
    expectInt(spy.wrapAtCall, row.expectedWrap, "wrap committed before callback");
    expectBits(output, row.expectedOutput, "composition.output");
    checkHistory(state, row);
    spy.history = nullptr;
}

void checkContinuousTraces()
{
    currentFamily = "trace";
    std::size_t covered = 0;
    for (const auto& trace : kTraceRanges) {
        expectCondition(trace.count != 0 && trace.begin == covered
                            && trace.begin + trace.count <= countOf(kTraceSteps),
                        "trace range bounded and contiguous");
        if (trace.count == 0 || trace.begin + trace.count > countOf(kTraceSteps))
            continue;
        auto state = initialHistory(kTraceSteps[trace.begin]);
        for (std::size_t i = trace.begin; i < trace.begin + trace.count; ++i) {
            currentRow = i;
            const auto& row = kTraceSteps[i];
            expectBits(state.phase, row.initialPhase, "continuous initial phase");
            expectBits(state.previous, row.initialPrevious, "continuous previous");
            expectInt(state.wrap, row.initialWrap, "continuous wrap");
            checkStages(row);
            checkComposition(row, state);
        }
        covered += trace.count;
    }
    expectCondition(covered == countOf(kTraceSteps), "all trace steps visited");
}

void checkAnalyticOrderingAndEdges()
{
    currentFamily = "analytic";
    currentRow = 0;
    expectBits(lw::warpPhase(fromBits(0x80000000u), fromBits(0x00000000u)),
               0x80000000u, "warp negative zero bypass with positive zero amount");
    expectBits(lw::warpPhase(fromBits(0x80000000u), fromBits(0x80000000u)),
               0x80000000u, "warp negative zero bypass with negative zero amount");

    // At this legal split the discarded lower quotient can overflow. Only the
    // selected result is in scope; no exception-flag assertion or fenv change.
    expectBits(lw::splitPhase(fromBits(0x3f400000u), fromBits(0x00000001u)),
               0x3f600000u, "split selected upper survives discarded overflow");

    lw::PhaseHistory history {fromBits(0), fromBits(0x3e800000u), 17};
    lw::Parameters original {fromBits(0), fromBits(0), fromBits(0x3f000000u), 0};
    spy = {};
    spy.history = &history;
    spy.returnWord = 0x3f800000u;
    spy.mutateParameters = &original;
    const float inverted = lw::sampleWithSine(fromBits(0x3e800000u), original,
                                             history, suppliedSine);
    expectCondition(spy.calls == 1, "mutable invert callback exactly once");
    expectWord(spy.seenArgument, 0, "mutable invert zero angle");
    expectCondition(original.invert == 255, "callback changed original parameters");
    expectBits(inverted, 0, "invert read after callback return");
    expectWord(spy.phaseAtCall, 0x3e800000u, "mutation callback phase");
    expectWord(spy.previousAtCall, 0x3e800000u, "mutation callback previous");
    expectInt(spy.wrapAtCall, 17, "mutation callback retained wrap");
    expectBits(history.phase, 0x3e800000u, "mutation final phase");
    expectBits(history.previous, 0x3e800000u, "mutation final previous");
    expectInt(history.wrap, 17, "mutation final wrap");
    spy = {};

    // Only this exact zero-angle analytic anchor evaluates the system provider.
    lw::PhaseHistory systemHistory {fromBits(0), fromBits(0x3e800000u), -23};
    const lw::Parameters systemParameters {fromBits(0), fromBits(0),
                                           fromBits(0x3f000000u), 0};
    const float output = lw::sampleSystem(fromBits(0x3e800000u),
                                          systemParameters, systemHistory);
    expectBits(output, 0x3f000000u, "system zero-angle anchor only");
    expectBits(systemHistory.phase, 0x3e800000u, "system anchor phase");
    expectBits(systemHistory.previous, 0x3e800000u, "system anchor previous");
    expectInt(systemHistory.wrap, -23, "system anchor retained wrap");
}

} // namespace

int main()
{
    const std::uint64_t fpcrBefore = readFPCR();
    expectCondition(isArm64, "OWN ARM64 test target");
    expectCondition(std::fegetround() == FE_TONEAREST, "observe RN-even without setting it");
    expectCondition(fpcrBefore == 0, "observe FPCR zero without setting it");
    expectCondition(countOf(kGrid) + countOf(kTraceSteps) <= 4000, "frozen fixture budget");
    if (failures != 0)
        return 1;

    currentFamily = "grid";
    for (std::size_t i = 0; i < countOf(kGrid); ++i) {
        currentRow = i;
        const auto& row = kGrid[i];
        checkStages(row);
        auto history = initialHistory(row);
        checkComposition(row, history);
    }
    checkContinuousTraces();
    checkAnalyticOrderingAndEdges();
    currentFamily = "environment";
    expectCondition(std::fegetround() == FE_TONEAREST, "RN control retained");
    expectCondition(readFPCR() == fpcrBefore && fpcrBefore == 0, "FPCR control retained");

    std::printf("{\"scope\":\"isolated OWN supplied-parameter shape0 wave/state\","
                "\"checks\":%llu,\"failures\":%llu,\"grid_cases\":%zu,"
                "\"trace_cases\":%zu,\"traces\":%zu,\"FPCR\":%llu,"
                "\"system_provider_anchors\":1,\"native_admitted\":false,"
                "\"public_activation\":false}\n",
                static_cast<unsigned long long>(checks),
                static_cast<unsigned long long>(failures),
                countOf(kGrid), countOf(kTraceSteps), countOf(kTraceRanges),
                static_cast<unsigned long long>(fpcrBefore));
    return failures == 0 ? 0 : 1;
}
