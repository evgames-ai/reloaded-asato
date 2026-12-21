#include "RecoveredMacTapeOuter.hpp"

#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace reloaded::dsp::timefx::tape::mac::outer {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559
              && std::numeric_limits<float>::radix == 2
              && std::numeric_limits<float>::digits == 24);
static_assert(std::is_trivially_copyable_v<DriveResult>
              && std::is_trivially_copyable_v<DcResult>
              && std::is_trivially_copyable_v<FilterResult>
              && std::is_trivially_copyable_v<FollowerResult>);
// Every output byte belongs to a field written before publication.
static_assert(sizeof(DriveResult) == 33 * sizeof(float));
static_assert(sizeof(DcResult) == 33 * sizeof(float));
static_assert(sizeof(FilterResult) == 34 * sizeof(float));
static_assert(sizeof(FollowerResult) == 2 * sizeof(float));

#if defined(__APPLE__) && defined(__aarch64__)
namespace {

std::uint32_t word(const float& value) noexcept {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void copyFloat(float& destination, const float& source) noexcept {
    std::memcpy(&destination, &source, sizeof(float));
}

bool finite(const float& value) noexcept {
    return (word(value) & 0x7f800000u) != 0x7f800000u;
}

bool finite(const SmoothInputs& input) noexcept {
    return finite(input.target) && finite(input.coefficient) && finite(input.current);
}

bool finite(const Block32& input) noexcept {
    for (const float& value : input)
        if (!finite(value)) return false;
    return true;
}

bool fpEnvironment() noexcept {
    std::uint64_t value;
    asm volatile("mrs %0, fpcr" : "=r"(value) : : "memory");
    return value == 0 || value == (std::uint64_t{1} << 24);
}

float subtract(float left, float right) noexcept {
    float result;
    asm volatile("fsub %s0, %s1, %s2" : "=w"(result) : "w"(left), "w"(right));
    return result;
}

float multiply(float left, float right) noexcept {
    float result;
    asm volatile("fmul %s0, %s1, %s2" : "=w"(result) : "w"(left), "w"(right));
    return result;
}

float fused(float left, float right, float addend) noexcept {
    float result;
    asm volatile("fmadd %s0, %s1, %s2, %s3"
                 : "=w"(result) : "w"(left), "w"(right), "w"(addend));
    return result;
}

// Retained immediate 0x3e99999a; no decimal conversion or data provider.
constexpr float driveScale = 0x1.333334p-2f;

} // namespace

bool drive32(SmoothInputs input, DriveResult& result) noexcept {
    if (!fpEnvironment() || !finite(input)) return false;
    DriveResult staged;
    float current;
    copyFloat(current, input.current);
    for (unsigned i = 0; i < 32; ++i) {
        const float delta = subtract(input.target, current);
        if (!finite(delta)) return false;
        const float next = fused(delta, input.coefficient, current);
        if (!finite(next)) return false;
        const float scaled = multiply(next, driveScale);
        if (!finite(scaled)) return false;
        copyFloat(staged.scaled[i], scaled);
        copyFloat(current, next);
    }
    copyFloat(staged.current, current); // Final unscaled current.
    std::memcpy(&result, &staged, sizeof(staged));
    return true;
}

bool dc32(DcInputs input, DcResult& result) noexcept {
    if (!fpEnvironment() || !finite(input.smooth) || !finite(input.audio)) return false;
    DcResult staged;
    float current;
    copyFloat(current, input.smooth.current);
    for (unsigned i = 0; i < 32; ++i) {
        const float delta = subtract(input.smooth.target, current);
        if (!finite(delta)) return false;
        const float next = fused(delta, input.smooth.coefficient, current);
        if (!finite(next)) return false;
        const float audio = subtract(input.audio[i], next);
        if (!finite(audio)) return false;
        copyFloat(staged.audio[i], audio);
        copyFloat(current, next);
    }
    copyFloat(staged.current, current);
    std::memcpy(&result, &staged, sizeof(staged));
    return true;
}

bool filter32(FilterInputs input, FilterResult& result) noexcept {
    if (!fpEnvironment() || !finite(input.b0) || !finite(input.b1) || !finite(input.a)
        || !finite(input.h0) || !finite(input.h1) || !finite(input.audio)) return false;
    FilterResult staged;
    float h0, h1;
    copyFloat(h0, input.h0);
    copyFloat(h1, input.h1);
    for (unsigned i = 0; i < 32; ++i) {
        const float y = fused(input.b0, input.audio[i], h0);
        if (!finite(y)) return false;
        float nextH0;
        copyFloat(nextH0, h1); // Raw copy; not an FZ arithmetic consumption.
        const float product = multiply(input.b1, input.audio[i]);
        if (!finite(product)) return false;
        const float nextH1 = fused(input.a, y, product);
        if (!finite(nextH1)) return false;
        copyFloat(staged.audio[i], y);
        copyFloat(h0, nextH0);
        copyFloat(h1, nextH1);
    }
    copyFloat(staged.h0, h0);
    copyFloat(staged.h1, h1);
    std::memcpy(&result, &staged, sizeof(staged));
    return true;
}

bool followerTail(FollowerInputs input, FollowerResult& result) noexcept {
    if (!fpEnvironment() || !finite(input.peak) || !finite(input.coefficient)
        || !finite(input.envelope)) return false;
    const std::uint32_t peak = word(input.peak);
    if ((peak & 0x80000000u) != 0 && (peak & 0x7fffffffu) != 0) return false;
    const float difference = subtract(input.envelope, input.peak);
    if (!finite(difference)) return false;
    const float next = fused(input.coefficient, difference, input.peak);
    if (!finite(next)) return false;
    FollowerResult staged;
    copyFloat(staged.envelope, next);
    copyFloat(staged.last, next);
    std::memcpy(&result, &staged, sizeof(staged));
    return true;
}

#else

// Unsupported target: explicit rejection, never another numerical backend.
bool drive32(SmoothInputs, DriveResult&) noexcept { return false; }
bool dc32(DcInputs, DcResult&) noexcept { return false; }
bool filter32(FilterInputs, FilterResult&) noexcept { return false; }
bool followerTail(FollowerInputs, FollowerResult&) noexcept { return false; }

#endif

} // namespace reloaded::dsp::timefx::tape::mac::outer
