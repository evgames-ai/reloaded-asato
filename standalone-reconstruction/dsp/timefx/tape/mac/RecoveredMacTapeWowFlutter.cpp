#include "RecoveredMacTapeWowFlutter.hpp"

#include <cstdint>
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "T11 supplied-value numerical leaf requires Apple ARM64; no fallback"
#endif

namespace reloaded::dsp::timefx::tape::mac::wowflutter {
namespace {

static_assert(std::numeric_limits<float>::is_iec559
              && std::numeric_limits<float>::radix == 2
              && std::numeric_limits<float>::digits == 24);
static_assert(sizeof(std::uintptr_t) == 8 && sizeof(std::uint32_t) == 4);

struct Range { std::uintptr_t first; std::uintptr_t last; };

bool range(const void* pointer, std::size_t bytes, std::size_t alignment,
           Range& result) noexcept {
    const auto first = reinterpret_cast<std::uintptr_t>(pointer);
    constexpr auto maximum = std::numeric_limits<std::uintptr_t>::max();
    if (!pointer || bytes == 0 || first % alignment != 0
        || first > maximum - bytes) return false;
    result = {first, first + bytes};
    return true;
}

bool overlaps(const Range& left, const Range& right) noexcept {
    return left.first < right.last && right.first < left.last;
}

bool activeSpan(const ReadSpan& span, const Range& result) noexcept {
    constexpr auto maximum = std::numeric_limits<std::size_t>::max();
    if (span.count == 0 || span.count > maximum / sizeof(float)) return false;
    Range storage;
    return range(span.data, span.count * sizeof(float), alignof(float), storage)
        && !overlaps(storage, result);
}

std::uint32_t word(const float& value) noexcept {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

float fromWord(std::uint32_t bits) noexcept {
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

void copyFloat(float& destination, const float& source) noexcept {
    std::memcpy(&destination, &source, sizeof(float));
}

bool finite(const float& value) noexcept {
    return (word(value) & 0x7f800000u) != 0x7f800000u;
}

bool cell(const ReadSpan& span, std::size_t index, float& value) noexcept {
    if (index >= span.count) return false;
    std::memcpy(&value, span.data + index, sizeof(float));
    return finite(value);
}

bool environment() noexcept {
    std::uint64_t value;
    asm volatile("mrs %0, fpcr" : "=r"(value) : : "memory");
    return value == 0 || value == (std::uint64_t{1} << 24);
}

// Each wrapper performs exactly one binary32 instruction and validates its
// rounded result. FMADD/FMSUB/FNMSUB have no separately checked product.
bool add(float a, float b, float& out) noexcept {
    asm volatile("fadd %s0, %s1, %s2" : "=w"(out) : "w"(a), "w"(b));
    return finite(out);
}
bool subtract(float a, float b, float& out) noexcept {
    asm volatile("fsub %s0, %s1, %s2" : "=w"(out) : "w"(a), "w"(b));
    return finite(out);
}
bool multiply(float a, float b, float& out) noexcept {
    asm volatile("fmul %s0, %s1, %s2" : "=w"(out) : "w"(a), "w"(b));
    return finite(out);
}
bool fmadd(float a, float b, float c, float& out) noexcept {
    asm volatile("fmadd %s0, %s1, %s2, %s3"
                 : "=w"(out) : "w"(a), "w"(b), "w"(c));
    return finite(out);
}
bool fmsub(float a, float b, float c, float& out) noexcept {
    // A64 FMSUB = c - a*b.
    asm volatile("fmsub %s0, %s1, %s2, %s3"
                 : "=w"(out) : "w"(a), "w"(b), "w"(c));
    return finite(out);
}
bool fnmsub(float a, float b, float c, float& out) noexcept {
    // A64 FNMSUB = a*b - c.
    asm volatile("fnmsub %s0, %s1, %s2, %s3"
                 : "=w"(out) : "w"(a), "w"(b), "w"(c));
    return finite(out);
}
bool maximumNumber(float a, float b, float& out) noexcept {
    asm volatile("fmaxnm %s0, %s1, %s2" : "=w"(out) : "w"(a), "w"(b));
    return finite(out);
}
bool roundPositive(float value, float& out) noexcept {
    asm volatile("frintp %s0, %s1" : "=w"(out) : "w"(value));
    return finite(out);
}
std::uint32_t convertPositive(float value) noexcept {
    std::uint32_t out;
    asm volatile("fcvtpu %w0, %s1" : "=r"(out) : "w"(value));
    return out;
}
bool greater(float a, float b) noexcept {
    unsigned out;
    asm volatile("fcmp %s1, %s2\n\tcset %w0, gt"
                 : "=r"(out) : "w"(a), "w"(b) : "cc");
    return out != 0;
}

std::uint32_t add32(std::uint32_t a, std::uint32_t b) noexcept {
    return static_cast<std::uint32_t>(a + b);
}
std::uint32_t subtract32(std::uint32_t a, std::uint32_t b) noexcept {
    return static_cast<std::uint32_t>(a - b);
}

struct PolynomialTerms { float t, u, v, w, q, r; };

bool terms(float phase, PolynomialTerms& out) noexcept {
    float q0;
    return multiply(phase, fromWord(0x3be38e39u), out.t)
        && fmadd(phase, fromWord(0x3be38e39u), fromWord(0xbf800000u), out.u)
        && fmadd(phase, fromWord(0x3be38e39u), fromWord(0xc0000000u), out.v)
        && fmadd(phase, fromWord(0xbb638e39u), fromWord(0xbf000000u), out.w)
        && multiply(phase, fromWord(0x3a97b426u), q0)
        && fnmsub(out.t, q0, q0, out.q)
        && fmadd(out.t, out.q, out.q, out.r);
}

// One sample, called exactly three times per actual wow event. The order is
// y, rounded y*a2, newZ2, first, newZ1; both first/last use old history.
bool singleFilter(float& sample, const std::array<float, 5>& c,
                  FilterHistory& history) noexcept {
    for (const float& coefficient : c) if (!finite(coefficient)) return false;
    if (!finite(history.z1) || !finite(history.z2)) return false;
    float y, second, newZ2, first, newZ1;
    if (!fmadd(sample, c[0], history.z1, y)
        || !multiply(y, c[4], second)
        || !fnmsub(sample, c[2], second, newZ2)
        || !fmadd(sample, c[1], history.z2, first)
        || !fmsub(y, c[3], first, newZ1)) return false;
    copyFloat(history.z1, newZ1);
    copyFloat(history.z2, newZ2);
    copyFloat(sample, y);
    return true;
}

bool wow32(const Inputs& input, const Range& resultRange, WowState& state,
           Block32& output) noexcept {
    const auto& p = input.parameters;
    float level;
    if (!multiply(p.wowGain, p.wowLevel, level)) return false;
    bool tableChecked = false;
    for (unsigned j = 0; j < 32; ++j) {
        const std::uint32_t point = state.pointIndex;
        const std::uint32_t next = (point + 1u) & 3u;
        const std::uint32_t secondPoint = (point + 2u) & 3u;
        const std::uint32_t previous = (point - 1u) & 3u;
        PolynomialTerms t;
        if (!terms(state.phase, t)) return false;
        float termD, temporary, termB, polynomial;
        if (!multiply(t.r, state.points[point], termD)
            || !multiply(state.points[previous], t.t, temporary)
            || !fnmsub(state.points[secondPoint], t.u, temporary, temporary)
            || !multiply(t.q, state.points[next], termB)
            || !fmadd(t.w, temporary, termB, temporary)
            || !fmsub(temporary, t.v, termD, polynomial)
            || !multiply(level, polynomial, output[j])) return false;
        if (!add(state.phase, p.sharedIncrement, state.phase)) return false;
        if (greater(state.phase, fromWord(0x43100000u))) {
            if (!add(state.phase, fromWord(0xc3100000u), state.phase)) return false;
            state.pointIndex = next;
            // These are the FIRST descriptor/length/index validations. At
            // K=0 only raw ModelState copying touches the masked index bits.
            if (!tableChecked) {
                if (!activeSpan(input.wowTable, resultRange)
                    || input.wowLength <= 0
                    || input.wowTable.count < static_cast<std::size_t>(input.wowLength))
                    return false;
                tableChecked = true;
            }
            if (state.tableIndex < 0 || state.tableIndex >= input.wowLength)
                return false;
            float sample;
            if (!cell(input.wowTable, static_cast<std::size_t>(state.tableIndex), sample))
                return false;
            for (unsigned filter = 0; filter < 3; ++filter)
                if (!singleFilter(sample, p.coefficients[filter], state.histories[filter]))
                    return false;
            copyFloat(state.points[next], sample);
            // 0<=index<length<=INT32_MAX makes index+1 representable.
            state.tableIndex = static_cast<std::int32_t>((state.tableIndex + 1) % input.wowLength);
        }
    }
    return true;
}

bool flutter32(const Inputs& input, FlutterState& state, Block32& output) noexcept {
    const auto length = input.flutterLength;
    for (unsigned j = 0; j < 32; ++j) {
        const std::int32_t index = state.tableIndex;
        // The entry domain makes index+3 fit int32. All remainders are
        // signed/truncate-to-zero, with the admitted nonnegative operands.
        const std::int32_t next = (index + 1) % length;
        const std::int32_t second = (index + 2) % length;
        const std::int32_t third = (index + 3) % length;
        float point0, point1, point2, point3;
        if (!cell(input.flutterTable, static_cast<std::size_t>(index), point0)
            || !cell(input.flutterTable, static_cast<std::size_t>(next), point1)
            || !cell(input.flutterTable, static_cast<std::size_t>(second), point2)
            || !cell(input.flutterTable, static_cast<std::size_t>(third), point3))
            return false;
        PolynomialTerms t;
        if (!terms(state.phase, t)) return false;
        float temporary, term0, tail, difference, amplitude;
        if (!multiply(point2, t.t, temporary)
            || !fnmsub(point1, t.u, temporary, temporary)
            || !multiply(t.q, point0, term0)
            || !fmadd(t.w, temporary, term0, temporary)
            || !fmadd(t.r, point3, fromWord(0xbf800000u), tail)
            || !fmsub(temporary, t.v, tail, difference)
            || !fmadd(difference, input.parameters.flutterDepth, fromWord(0x3f800000u), amplitude)
            || !maximumNumber(amplitude, fromWord(0x00000000u), output[j]))
            return false;
        if (!add(state.phase, input.parameters.sharedIncrement, state.phase)) return false;
        if (greater(state.phase, fromWord(0x43100000u))) {
            if (!add(state.phase, fromWord(0xc3100000u), state.phase)) return false;
            state.tableIndex = next;
        }
    }
    return true;
}

bool ringCell(std::uint32_t index, unsigned prior,
              const std::array<RingWrite, 32>& writes, const ReadSpan& initial,
              float& out) noexcept {
    // Search ONLY already appended writes, newest first. A shadowed initial
    // cell is never loaded or tested, and the current sample is not visible.
    for (unsigned n = prior; n > 0; --n) {
        const RingWrite& write = writes[n - 1];
        if (write.index == index) {
            copyFloat(out, write.value);
            return finite(out);
        }
    }
    return cell(initial, static_cast<std::size_t>(index), out);
}

bool ring32(const Inputs& input, const Block32& delays, const Block32& amplified,
            Result& staged) noexcept {
    std::uint32_t write = input.writeIndex;
    const std::uint32_t size = input.ringSize;
    for (unsigned j = 0; j < 32; ++j) {
        float d, ceilingFloat;
        if (!maximumNumber(delays[j], fromWord(0x40000000u), d)
            || !roundPositive(d, ceilingFloat)) return false;
        // Positive binary32 ordering proves 2<=ceil<2^32 before FCVTPU,
        // avoiding a saturated/invalid integer conversion.
        const std::uint32_t ceilingBits = word(ceilingFloat);
        if (ceilingBits < 0x40000000u || ceilingBits >= 0x4f800000u) return false;
        const std::uint32_t ceiling = convertPositive(d);
        float fraction, m2, m3, half, q0, q;
        if (!subtract(ceilingFloat, d, fraction)
            || !add(fraction, fromWord(0xc0000000u), m2)
            || !add(fraction, fromWord(0xc0400000u), m3)
            || !multiply(fraction, fromWord(0x3f000000u), half)
            || !multiply(m2, fromWord(0x3e2aaaabu), q0)
            || !fnmsub(fraction, q0, q0, q)) return false;
        // Each low32 wrap occurs BEFORE its unsigned division/remainder.
        const std::uint32_t read = subtract32(add32(write, size), ceiling) % size;
        const std::uint32_t next = add32(read, 1u) % size;
        const std::uint32_t previous1 = subtract32(add32(read, size), 1u) % size;
        const std::uint32_t previous2 = subtract32(add32(read, size), 2u) % size;
        float pPrevious2, pPrevious1, pCurrent, pNext;
        if (!ringCell(previous2, j, staged.writes, input.initialRing, pPrevious2)
            || !ringCell(previous1, j, staged.writes, input.initialRing, pPrevious1)
            || !ringCell(read, j, staged.writes, input.initialRing, pCurrent)
            || !ringCell(next, j, staged.writes, input.initialRing, pNext)) return false;
        float r, s, h, temporary, tail, sample;
        if (!multiply(q, fraction, r)
            || !multiply(half, m2, s)
            || !fnmsub(fraction, half, half, h)
            || !multiply(h, pCurrent, temporary)
            || !multiply(r, pNext, tail)
            || !fmadd(q, pPrevious2, temporary, temporary)
            || !fnmsub(s, pPrevious1, temporary, temporary)
            || !fmadd(temporary, m3, tail, sample)) return false;
        copyFloat(staged.audio[j], sample);
        // All four reads and interpolation precede this sample's append.
        staged.writes[j].index = write;
        copyFloat(staged.writes[j].value, amplified[j]);
        write = add32(write, 1u) % size;
    }
    staged.writeIndex = write;
    return true;
}

} // namespace

bool process32(const Inputs& input, Result& result) noexcept {
    // The sole FPCR read. No FP control write or scope/provider is present.
    if (!environment()) return false;
    Range inputRange, resultRange;
    if (!range(&input, sizeof(input), alignof(Inputs), inputRange)
        || !range(&result, sizeof(result), alignof(Result), resultRange)
        || overlaps(inputRange, resultRange)) return false;
    if (!finite(input.state.wow.phase) || !finite(input.state.flutter.phase)
        || input.state.wow.pointIndex >= 4
        || !finite(input.parameters.wowLevel) || !finite(input.parameters.wowGain)
        || !finite(input.parameters.sharedIncrement) || !finite(input.parameters.flutterDepth))
        return false;
    for (const float& point : input.state.wow.points) if (!finite(point)) return false;
    for (const float& sample : input.audio) if (!finite(sample)) return false;
    // Flutter and ring are always active. A full safe physical table backing
    // its logical length is the explicit conservative OWN domain.
    if (input.flutterLength <= 0
        || input.flutterLength > std::numeric_limits<std::int32_t>::max() - 2
        || input.state.flutter.tableIndex < 0
        || input.state.flutter.tableIndex >= input.flutterLength
        || !activeSpan(input.flutterTable, resultRange)
        || input.flutterTable.count < static_cast<std::size_t>(input.flutterLength)
        || input.ringSize == 0 || input.writeIndex >= input.ringSize
        || !activeSpan(input.initialRing, resultRange)
        || input.initialRing.count < static_cast<std::size_t>(input.ringSize)) return false;
    Result staged;
    // Bit-preserves dormant wow index/histories without interpreting them.
    std::memcpy(&staged.state, &input.state, sizeof(ModelState));
    Block32 wow, flutter, delays, amplified;
    if (!wow32(input, resultRange, staged.state.wow, wow)
        || !flutter32(input, staged.state.flutter, flutter)) return false;
    for (unsigned j = 0; j < 32; ++j)
        if (!fmadd(fromWord(0x42400001u), wow[j], fromWord(0x43700001u), delays[j]))
            return false;
    for (unsigned j = 0; j < 32; ++j)
        if (!multiply(flutter[j], input.audio[j], amplified[j])) return false;
    if (!ring32(input, delays, amplified, staged)) return false;
    // All112 logical words are initialized; Result's frozen layout has no
    // padding. No byte of the previous result is read, including on false.
    std::memcpy(&result, &staged, sizeof(Result));
    return true;
}

} // namespace reloaded::dsp::timefx::tape::mac::wowflutter
