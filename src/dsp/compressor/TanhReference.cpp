#include "RecoveredCrtTanh.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: TanhReference PE corpus.bin output.bin");
        const auto data = reloaded::oracle::readFile(argv[2]);
        if (data.empty() || data.size()%4) throw std::runtime_error("Bad tanh corpus");
#ifdef TANH_REFERENCE_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x1421960e4, 652, true}, {0x14164f194, 31, true},
            {0x141653810, 26, true}, {0x141653d98, 15, true},
            {0x145cdf750, 4, false}, {0x145cdf93c, 4, false},
            {0x145cdfa54, 4, false}, {0x145cdfb40, 4, false},
            {0x145cdfba0, 4, false}, {0x145cdffc8, 4, false},
            {0x145ce0278, 4, false}, {0x145ce3e10, 308, false}
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
#endif
        std::ofstream output(argv[3], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write tanh result");
        for (std::size_t p=0; p<data.size(); p+=4) {
            float input;
            std::memcpy(&input, data.data()+p, 4);
#ifdef TANH_REFERENCE_X86
            using Function = float (__attribute__((ms_abi)) *)(float);
            const float result = reinterpret_cast<Function>(0x1421960e4)(input);
#else
            const float result = reloaded::dsp::compressor::crtTanh(input);
#endif
            output.write(reinterpret_cast<const char*>(&result), 4);
        }
        if (!output) throw std::runtime_error("Cannot finalize tanh output");
        return 0;
    } catch (const std::exception& e) {std::cerr << e.what() << '\n'; return 1;}
}
