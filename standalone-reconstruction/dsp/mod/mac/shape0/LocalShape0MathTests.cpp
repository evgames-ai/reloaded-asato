#include "LocalShape0Math.hpp"

#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <iterator>
#include <limits>

namespace model = reloaded::dsp::mod::local_shape0;

namespace {
static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24);
static_assert(FLT_MAX_EXP == 128 && FLT_EVAL_METHOD == 0);
static_assert(std::numeric_limits<float>::is_iec559);

std::uint32_t bits(float value) {
    std::uint32_t word;
    std::memcpy(&word, &value, sizeof(word));
    return word;
}
float fromBits(std::uint32_t word) {
    float value;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}

struct AngleVector {
    std::uint32_t input, expected, unfusedNegativeControl, legacyNegativeControl;
};
struct OutputVector { std::uint32_t sine, expected, inverted; };
#include "RoundingVectors.inc"

unsigned checks = 0, failures = 0;
void require(bool passed, const char* label, std::uint32_t input = 0) {
    ++checks;
    if (!passed) {
        ++failures;
        std::cerr << label << " input=0x" << std::hex << input << std::dec << '\n';
    }
}

unsigned spyCalls = 0;
std::uint32_t spyArgument = 0;
float spyReturn = 0.f;
float spy(float argument) {
    ++spyCalls;
    spyArgument = bits(argument);
    return spyReturn;
}
} // namespace

int main() {
    // Observe the baseline; do not alter rounding, flushing, exceptions or flags.
    require(std::fegetround() == FE_TONEAREST, "RN-even environment required");
    std::uint64_t fpcr = 0;
#if defined(__aarch64__) || defined(__arm64__)
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    require((fpcr & (std::uint64_t(3) << 22)) == 0, "FPCR rounding baseline");
    require((fpcr & (std::uint64_t(1) << 24)) == 0, "FPCR FZ baseline");
#else
#error This local qualification target requires ARM64.
#endif
    if (failures) return 1;

    unsigned distinguishesUnfused = 0, distinguishesLegacy = 0;
    for (const auto& row : kAngles) {
        require(bits(model::affineAngle(fromBits(row.input))) == row.expected,
                "exact affine angle", row.input);
        distinguishesUnfused += row.expected != row.unfusedNegativeControl;
        distinguishesLegacy += row.expected != row.legacyNegativeControl;
    }
    require(distinguishesUnfused != 0, "fixtures distinguish unfused angle");
    require(distinguishesLegacy != 0, "fixtures distinguish legacy grouping");

    constexpr std::uint8_t invertValues[]{0, 1, 2, 128, 255};
    for (const auto& row : kOutputs) {
        for (const auto invert : invertValues) {
            const auto expected = invert == 0 ? row.expected : row.inverted;
            require(bits(model::affineOutput(fromBits(row.sine), invert)) == expected,
                    "exact affine output and nonzero invert", row.sine);
        }
    }

    // Analytic anchors are independent of the generated table and sine provider.
    require(bits(model::affineAngle(.25f)) == 0, "quarter-cycle positive-zero angle");
    require(bits(model::affineAngle(0.f)) == 0xbfc90fdbu, "negative pi/2 angle");
    require(bits(model::affineAngle(.5f)) == 0x3fc90fdbu, "positive pi/2 angle");
    require(bits(model::affineAngle(.75f)) == 0x40490fdbu, "pi angle");
    require(bits(model::affineOutput(-1.f, 0)) == 0, "negative endpoint positive zero");
    require(bits(model::affineOutput(1.f, 0)) == 0x3f800000u, "positive endpoint one");
    require(bits(model::affineOutput(-0.f, 0)) == 0x3f000000u, "negative zero sine");

    // Callback checks establish the composed OWN call's argument/count/wiring.
    // They do not assume a sine implementation or native field side effects.
    for (const auto& row : kAngles) {
        for (const auto invert : invertValues) {
            spyCalls = 0;
            spyArgument = 0;
            spyReturn = 1.f;
            const auto output = model::sampleWithSine(fromBits(row.input), invert, spy);
            require(spyCalls == 1, "one supplied-sine callback", row.input);
            require(spyArgument == row.expected, "callback argument exact bits", row.input);
            require(bits(output) == (invert ? 0u : 0x3f800000u),
                    "callback output/invert wiring", row.input);
        }
    }

    // sinf(+0) = +0 is a standard analytic anchor. Other provider values are
    // deliberately not compared to the provider itself as a fidelity oracle.
    require(bits(model::sampleNormalizedShape0(.25f, 0)) == 0x3f000000u,
            "system sine zero anchor");
    require(bits(model::sampleNormalizedShape0(.25f, 255)) == 0x3f000000u,
            "system sine zero anchor inverted");

    std::cout << "{\"scope\":\"isolated OWN normalized affine tail\","
              << "\"checks\":" << checks << ",\"failures\":" << failures
              << ",\"angle_cases\":" << std::size(kAngles)
              << ",\"output_cases\":" << std::size(kOutputs)
              << ",\"distinguishes_unfused\":" << distinguishesUnfused
              << ",\"distinguishes_legacy\":" << distinguishesLegacy
              << ",\"FPCR\":" << fpcr
              << ",\"native_admitted\":false,\"public_activation\":false}\n";
    return failures ? 1 : 0;
}
