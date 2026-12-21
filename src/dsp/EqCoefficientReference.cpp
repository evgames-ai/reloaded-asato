#include "ReviewedPeImage.hpp"
#include "RecoveredEqLeaf.hpp"
#include <cmath>
#include <iostream>

struct Case {
    float referenceRate, frequency, q, gain;
    float coefficients[5];
};
static_assert(sizeof(Case) == 36);

#ifdef EQ_COEFFICIENT_X86
#if !defined(__x86_64__)
#error Original coefficient oracle requires x86-64
#endif
static constexpr reloaded::oracle::Region regions[] {
    { 0x142187c40, 229, true }, // actual type4 generator
    { 0x1403e9620, 5, true }, // original cosf forwarding stub
    { 0x1403e9640, 5, true }, // original sinf forwarding stub
    { 0x142193090, 1279, true }, // original cosf, reviewed scalar paths
    { 0x142194b30, 1782, true }, // original sinf, reviewed scalar paths
    { 0x1416429a8, 100, true }, // original fmaxf
    { 0x1416464b0, 73, true }, // fmaxf's classifier
    { 0x145cdf788, 4, false }, // gain floor
    { 0x145ce0208, 4, false }, // 2*pi
    { 0x145cdffc8, 4, false }, // 2
    { 0x145ce0668, 4, false }, // -2
    { 0x145cdfba0, 4, false }, // 1
    { 0x145ce34f0, 0xec0, false }, // reviewed trig literal ranges
    // Explicit harness setting: choose original non-dispatched scalar CRT path.
    // Its PE storage is uninitialized zero; product startup may change this flag.
    { 0x14624559c, 4, false, true },
};
#endif

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: EqCoefficientReference PE corpus output");
        const auto corpus = reloaded::oracle::readFile(argv[2]);
        if (corpus.empty() || corpus.size() % sizeof(Case)) throw std::runtime_error("Malformed corpus");
        std::ofstream output(argv[3], std::ios::binary);
#ifdef EQ_COEFFICIENT_X86
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        using Function = void (__attribute__((ms_abi)) *)(float*, float, float, float, float);
        const auto generator = reinterpret_cast<Function>(0x142187c40);
#endif
        for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(Case)) {
            Case item;
            std::memcpy(&item, corpus.data() + offset, sizeof(item));
            // Deliberate finite domain avoids non-finite/error/large-argument
            // CRT branches whose dependency closures are not mapped.
            if (!(std::isfinite(item.frequency) && item.frequency >= 0 &&
                  item.frequency < 24000 && item.referenceRate == 48000 &&
                  std::isfinite(item.q) && item.q >= 0.1f && item.q <= 20 &&
                  std::isfinite(item.gain) && item.gain >= 0.0001f && item.gain <= 16))
                throw std::runtime_error("Input outside reviewed arithmetic domain");
#ifdef EQ_COEFFICIENT_X86
            generator(item.coefficients, item.referenceRate, item.frequency, item.q, item.gain);
#else
            const auto c = reloaded::dsp::makeEqType4Coefficients(item.frequency, item.q, item.gain, item.referenceRate);
            const float coefficients[] { c.b0, c.b1, c.b2, c.a1, c.a2 };
            std::memcpy(item.coefficients, coefficients, sizeof(coefficients));
#endif
            output.write(reinterpret_cast<const char*>(&item), sizeof(item));
        }
        if (!output) throw std::runtime_error("Output failure");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
