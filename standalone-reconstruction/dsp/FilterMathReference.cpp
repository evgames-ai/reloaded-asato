#include "RecoveredFilterMath.hpp"
#include "ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: FilterMathReference PE corpus output");
        const auto corpus = reloaded::oracle::readFile(argv[2]);
        if (corpus.empty() || corpus.size() % 4) throw std::runtime_error("Invalid tan corpus");
#ifdef FILTER_MATH_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x142195a70, 1651, true}, {0x145ce3d20, 0xf0, false},
            {0x14624559c, 4, false, true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        using Tan = float (__attribute__((ms_abi)) *)(float);
#endif
        std::ofstream output(argv[3], std::ios::binary);
        for (std::size_t i = 0; i < corpus.size(); i += 4) {
            float value;
            std::memcpy(&value, corpus.data() + i, 4);
            if (!std::isfinite(value) || std::fabs(value) > 16.0f) throw std::runtime_error("Unreviewed tan argument");
#ifdef FILTER_MATH_X86
            value = reinterpret_cast<Tan>(0x142195a70)(value);
#else
            value = reloaded::dsp::crtFilterTan(value);
#endif
            output.write(reinterpret_cast<const char*>(&value), 4);
        }
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) {std::cerr << error.what() << '\n'; return 1;}
}
