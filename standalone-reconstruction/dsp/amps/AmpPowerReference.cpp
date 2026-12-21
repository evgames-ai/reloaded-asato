#include "RecoveredAmpPower.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: AmpPowerReference PE corpus output");
        const auto corpus = reloaded::oracle::readFile(argv[2]);
        if (corpus.size() % sizeof(float)) throw std::runtime_error("Malformed corpus");
#ifdef AMP_POWER_X86
        static constexpr reloaded::oracle::Region regions[] {
            // Only finite-base10 branches of scalar CRT; no error handlers.
            {0x141644c60, 0x1a6, true}, {0x141645120, 0x3b, true},
            {0x141645190, 8, true}, {0x141645200, 0x1a, true},
            {0x14530b4b4, 8, false}, {0x14530b4bc, 8, false},
            {0x14530b4c4, 8, false}, {0x14530b4cc, 8, false},
            {0x14530b4d4, 8, false}, {0x14530b4dc, 8, false},
            {0x14530b540, 16, false}, {0x14530b550, 16, false},
            {0x14530b560, 16, false}, {0x14530b570, 16, false},
            {0x14530b780, 8, false}, {0x145311010, 8, false},
            {0x145310c10, 512, false}, {0x14624559c, 4, false, true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        using Power = float (__attribute__((ms_abi)) *)(float, float);
#endif
        std::ofstream output(argv[3], std::ios::binary);
        for (std::size_t offset = 0; offset < corpus.size(); offset += 4) {
            float exponent; std::memcpy(&exponent, corpus.data() + offset, 4);
            if (!(exponent >= -32.f && exponent <= 32.f)) throw std::runtime_error("Exponent outside reviewed domain");
#ifdef AMP_POWER_X86
            const auto result = reinterpret_cast<Power>(0x141644c60)(10.f, exponent);
#else
            const auto result = reloaded::dsp::amps::pow10ForAudio(exponent);
#endif
            output.write(reinterpret_cast<const char*>(&result), 4);
        }
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
