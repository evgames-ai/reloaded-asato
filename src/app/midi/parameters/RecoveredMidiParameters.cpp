#include "RecoveredMidiParameters.hpp"
#include "../../../dsp/amps/RecoveredParameterMapping.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::midi::parameters
{
namespace
{
#include "NormalizedPowerTables.inc"
constexpr double powerExponential[64] {
#include "../../../dsp/amps/AmpPowerTable.inc"
};

std::uint64_t bits64 (double value) noexcept
{
    std::uint64_t word;
    std::memcpy (&word, &value, sizeof word);
    return word;
}
double double64 (std::uint64_t word) noexcept
{
    double value;
    std::memcpy (&value, &word, sizeof value);
    return value;
}
int nearestEven (double value) noexcept
{
    const double low = std::floor (value), fraction = value - low;
    const int integer = static_cast<int> (low);
    if (fraction < 0.5) return integer;
    if (fraction > 0.5) return integer + 1;
    return (integer & 1) ? integer + 1 : integer;
}

// Original CRT141644c60 CPU dispatch 0: positive base [0,1], positive
// exponent. Table reduction is double precision; expf(logf(x)*y) is different.
// The original underflow branch reports errno/FP flags through CRT machinery;
// only its +0 result is retained here. That branch is not executed by oracles.
float normalizedPower (float base, float exponent) noexcept
{
    if (base == 0.0f) return 0.0f;
    if (exponent == 1.0f) return base;
    const double input = static_cast<double> (base);
    const double delta = input - 1.0;
    double logarithm;
    if (std::fabs (delta) < 0.0625)
    {
        const double ratio = delta / (delta + 2.0);
        const double correction = ratio * delta;
        const double twice = ratio + ratio;
        const double square = twice * twice;
        const double lower = 0x1.9999999bac6d4p-7 * square + 0x1.55555555554e6p-4;
        const double upper = 0x1.c8034c85dfff0p-12 * square + 0x1.2492307f1519fp-9;
        const double cube = twice * square;
        const double fourth = square * square;
        const double seventh = fourth * cube;
        const double first = cube * lower, second = seventh * upper;
        const double combined = first + second;
        logarithm = delta + (combined - correction);
    }
    else
    {
        const auto inputBits = bits64 (input);
        const auto mantissa = inputBits & 0x000fffffffffffffull;
        const auto index = static_cast<unsigned> ((mantissa >> 44) + ((mantissa >> 43) & 1u));
        const auto exponentBits = static_cast<int> (inputBits >> 52) - 1023;
        const double rounded = double64 (std::uint64_t (index | 0x3fe00u) << 44);
        const double normalized = double64 (mantissa | 0x3fe0000000000000ull);
        const double residual = (rounded - normalized) * powerReciprocal[index];
        const double polynomial = (0x1.5555555555555p-2 * residual + 0.5) * (residual * residual) + residual;
        double high = static_cast<double> (exponentBits) * 0x1.62e42fefa39efp-1;
        high = high + powerLogarithm[index];
        logarithm = high - polynomial;
    }
    const double product = static_cast<double> (exponent) * logarithm;
    if (product <= -0x1.9d1da00000000p+6) return 0.0f;
    const auto integer = nearestEven (product * 0x1.71547652b82fep+6);
    const double residual = product - static_cast<double> (integer) * 0x1.62e42fefa39efp-7;
    const double squared = residual * residual;
    const double polynomial = squared * (0x1.5555555555555p-3 * residual + 0.5) + residual;
    const auto tableIndex = static_cast<unsigned> (integer) & 63u;
    const double fraction = polynomial * powerExponential[tableIndex] + powerExponential[tableIndex];
    const auto whole = (integer - static_cast<int> (tableIndex)) / 64;
    return static_cast<float> (double64 (bits64 (fraction) + (std::uint64_t (whole) << 52)));
}

float clamp01 (float value) noexcept
{
    if (value > 1.0f) return 1.0f;
    if (value < 0.0f) return 0.0f;
    return value;
}
float snapAndClamp (float minimum, float maximum, float step, float value) noexcept
{
    if (step > 0.0f)
        value = std::floor ((value - minimum) / step + 0.5f) * step + minimum;
    if (minimum < value && minimum < maximum)
        return value < maximum ? value : maximum;
    return minimum;
}
float normalizedToRange (const ParameterMapping& mapping, float value) noexcept
{
    float proportion = clamp01 (value);
    if (mapping.skew != 1.0f && proportion > 0.0f)
    {
        const float exponent = dsp::amps::crtParameterLog (proportion) / mapping.skew;
        if (exponent >= -100.0f)
            proportion = dsp::amps::crtParameterExp (exponent);
        else
        {
            // The same CRT142193990 dispatch-0 arithmetic below the shared
            // helper's qualified -100 boundary. Original scalar branch runs
            // down to scaled -9600; still smaller inputs return +0 via the
            // CRT underflow handler (whose errno/FP side effects are omitted).
            const double scaled = static_cast<double> (exponent) * 0x1.71547652b82fep+6;
            if (scaled < -9600.0)
                proportion = 0.0f;
            else
            {
                const int n = nearestEven (scaled);
                const auto index = static_cast<unsigned> (n) & 63u;
                const double residual = static_cast<double> (exponent) - static_cast<double> (n) * 0x1.62e42fefa39efp-7;
                const double square = residual * residual;
                const double correction = square * (residual * 0x1.5555555555555p-3 + 0.5) + residual;
                const double combined = correction * powerExponential[index] + powerExponential[index];
                const int whole = (n - static_cast<int> (index)) / 64;
                const double scale = double64 (std::uint64_t (whole + 1023) << 52);
                proportion = static_cast<float> (combined * scale);
            }
        }
    }
    return (mapping.maximum - mapping.minimum) * proportion + mapping.minimum;
}
} // namespace

bool isValidMapping (const ParameterMapping& mapping) noexcept
{
    if (mapping.kind == ParameterKind::boolean) return true;
    if (mapping.kind == ParameterKind::enumeration)
        return mapping.enumCount >= 2 && mapping.enumCount <= 65536;
    if (mapping.kind != ParameterKind::continuous && mapping.kind != ParameterKind::integer) return false;
    return std::isfinite (mapping.minimum) && std::isfinite (mapping.maximum)
        && mapping.minimum >= -1.0e8f && mapping.maximum <= 1.0e8f
        && mapping.minimum < mapping.maximum && std::isfinite (mapping.step) && mapping.step >= 0.0f
        && (mapping.kind == ParameterKind::integer
            || (std::isfinite (mapping.skew) && mapping.skew >= 0.125f && mapping.skew <= 8.0f));
}

float toNormalized (const ParameterMapping& mapping, float value) noexcept
{
    if (mapping.kind == ParameterKind::boolean) return value;
    if (mapping.kind == ParameterKind::enumeration) return value / static_cast<float> (mapping.enumCount - 1);
    const float proportion = clamp01 ((value - mapping.minimum) / (mapping.maximum - mapping.minimum));
    if (mapping.kind == ParameterKind::continuous && mapping.skew != 1.0f)
        return normalizedPower (proportion, mapping.skew);
    return proportion;
}

float fromNormalized (const ParameterMapping& mapping, float value) noexcept
{
    if (mapping.kind == ParameterKind::boolean) return value >= 0.5f ? 1.0f : 0.0f;
    if (mapping.kind == ParameterKind::enumeration)
        return std::round (static_cast<float> (mapping.enumCount - 1) * clamp01 (value));
    if (mapping.kind == ParameterKind::integer)
        return std::round ((mapping.maximum - mapping.minimum) * clamp01 (value) + mapping.minimum);
    return normalizedToRange (mapping, value);
}

float legalizeModelValue (const ParameterMapping& mapping, float value) noexcept
{
    if (mapping.kind == ParameterKind::boolean) return value >= 0.5f ? 1.0f : 0.0f;
    if (mapping.kind == ParameterKind::enumeration)
        return snapAndClamp (0.0f, static_cast<float> (mapping.enumCount - 1), 1.0f, value);
    return snapAndClamp (mapping.minimum, mapping.maximum, mapping.step, value);
}

bool applyNormalized (const ParameterMapping& mapping, float value, float& output) noexcept
{
    if (! isValidMapping (mapping) || ! std::isfinite (value)) return false;
    output = legalizeModelValue (mapping, fromNormalized (mapping, value));
    return true;
}

bool applyIncrement (const ParameterMapping& mapping, float current, std::int32_t increment, float& output) noexcept
{
    if (! isValidMapping (mapping) || ! std::isfinite (current)) return false;
    float value;
    if (mapping.kind == ParameterKind::continuous)
    {
        // 141864f60 calls the model's snapped normalizer (141862d00), then
        // its inverse (141862df0), before the setter's legalizer runs again.
        const float normalized = toNormalized (mapping, legalizeModelValue (mapping, current));
        value = fromNormalized (mapping, normalized + static_cast<float> (increment) * 0.01f);
    }
    else
        value = current + static_cast<float> (increment);
    output = legalizeModelValue (mapping, value);
    return true;
}

bool applyToggle (const ParameterMapping& mapping, float current, float& output) noexcept
{
    if (! isValidMapping (mapping) || ! std::isfinite (current)
        || (mapping.kind != ParameterKind::boolean
            && ! (mapping.kind == ParameterKind::enumeration && mapping.enumCount == 2))) return false;
    output = current >= 0.5f ? 0.0f : 1.0f;
    return true;
}
} // namespace reloaded::midi::parameters
