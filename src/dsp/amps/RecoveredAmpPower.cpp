#include "RecoveredAmpPower.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
constexpr double expTable[64] {
#include "AmpPowerTable.inc"
};
}
float pow10ForAudio(float exponent) noexcept {
    if (!(exponent >= -32.0f && exponent <= 32.0f)) return std::pow(10.0f, exponent);
    if (exponent == 0.0f) return 1.0f;
    // Base 10's reduction has index 64, zero residual, exponent 3. The
    // original log is 3 * double@14530b4bc + double@14530b780, in that order.
    constexpr double logTen = 0x1.26bb1bbb55515p+1;
    const double product = static_cast<double>(exponent) * logTen;
    const double scaled = product * 0x1.71547652b82fep+6;
    const auto integer = static_cast<std::int32_t>(std::nearbyint(scaled));
    const double residual = product - static_cast<double>(integer) * 0x1.62e42fefa39efp-7;
    const double squared = residual * residual;
    const double polynomial = squared * (0x1.5555555555555p-3 * residual + 0.5) + residual;
    const double fraction = polynomial * expTable[static_cast<std::uint32_t>(integer) & 63u]
                          + expTable[static_cast<std::uint32_t>(integer) & 63u];
    std::uint64_t word;
    std::memcpy(&word, &fraction, sizeof(word));
    const auto whole = integer >= 0 ? integer / 64 : -((-integer + 63) / 64);
    word += static_cast<std::uint64_t>(whole) << 52;
    double result;
    std::memcpy(&result, &word, sizeof(result));
    return static_cast<float>(result);
}
}
