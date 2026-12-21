#include "RecoveredFilterMath.hpp"
#include <cmath>

namespace reloaded::dsp {
namespace {
double tanPolynomial(double x) noexcept {
    const double squared = x * x;
    const double numerator = -0x1.19dba6efd6aadp-6 * squared + 0x1.8a8b0da56cb17p-2;
    const double denominator = (0x1.2e29003c692d9p-6 * squared - 0x1.07266d7b3511bp-1)
                             * squared + 0x1.27e84a3e73a2ep+0;
    const double ratio = numerator / denominator;
    return x + (squared * x) * ratio;
}
}

float crtFilterTan(float radians) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const double original = radians, absolute = std::fabs(original);
    if (!(absolute <= 16.0)) return std::tan(radians);
    if (absolute <= 0x1.921fb54442d18p-1) {
        if (absolute < 0x1p-27) return radians;
        if (absolute < 0x1p-13)
            return static_cast<float>(((original * original) * original) * 0x1.5555555555555p-2 + original);
        return static_cast<float>(tanPolynomial(original));
    }
    const int quadrant = static_cast<int>(absolute * 0x1.45f306dc9c883p-1 + 0.5);
    const double turns = quadrant;
    const double main = absolute - turns * 0x1.921fb54400000p+0;
    const double reduced = main - turns * 0x1.0b4611a626331p-34;
    double result = tanPolynomial(reduced);
    if (quadrant & 1) result = -1.0 / result;
    if (std::signbit(radians)) result = -result;
    return static_cast<float>(result);
}
}
