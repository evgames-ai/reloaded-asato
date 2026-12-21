#include "RecoveredCompFilters.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::compressor;
struct Packet {
    Biquad32State biquad;
    Tone32State tone;
    std::array<float, 32> input, output;
};
static_assert(sizeof(Packet) == 372);
int main(int argc, char** argv) {
    try {
        if (argc != 5) throw std::runtime_error("Usage: CompFilterReference PE biquad|tone|tone-inplace corpus output");
        const std::string mode = argv[2];
        const auto corpus = reloaded::oracle::readFile(argv[3]);
        if (corpus.empty() || corpus.size() % sizeof(Packet)) throw std::runtime_error("Invalid filter corpus");
#ifdef COMP_FILTER_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x142188300, 544, true}, {0x14218b150, 1139, true}, {0x145cdfba0, 4, false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
#endif
        std::ofstream output(argv[4], std::ios::binary);
        for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(Packet)) {
            Packet p;
            std::memcpy(&p, corpus.data() + offset, sizeof(p));
            if (mode == "biquad") {
#ifdef COMP_FILTER_X86
                using Function = void (__attribute__((ms_abi)) *)(void*, float*);
                reinterpret_cast<Function>(0x142188300)(&p.biquad, p.input.data());
#else
                processCompBiquadBlock32(p.input.data(), p.biquad);
#endif
            } else if (mode == "tone" || mode == "tone-inplace") {
                float* destination = mode == "tone" ? p.output.data() : p.input.data();
#ifdef COMP_FILTER_X86
                using Function = void (__attribute__((ms_abi)) *)(void*, const float*, float*);
                reinterpret_cast<Function>(0x14218b150)(&p.tone, p.input.data(), destination);
#else
                processCompToneBlock32(p.input.data(), destination, p.tone);
#endif
            } else throw std::runtime_error("Unknown filter mode");
            output.write(reinterpret_cast<const char*>(&p), sizeof(p));
        }
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
