// Reviewed raw compressor-network oracle, separate from the application.
#include "RecoveredCompNetwork.hpp"
#include "../ReviewedPeImage.hpp"
#include <algorithm>
#include <iostream>

using namespace reloaded::dsp::compressor;
// Serialize float arrays explicitly; C++ object alignment/padding is not a
// corpus or native-object ABI. Native SIMD arrays below are aligned to 32.
inline constexpr std::size_t words = 1233;
struct Packet {
    alignas(32) NetworkWeights weights;
    alignas(32) NetworkCondition condition;
    alignas(32) NetworkState state;
    alignas(32) std::array<float, 32> input {}, output {};
};

template <typename F> void fields(Packet& p, F&& f) {
    f(p.weights.inputFirst); f(p.weights.recurrentFirst); f(p.weights.inputSecond);
    f(p.weights.recurrentSecond); f(p.weights.output); f(p.weights.biases);
    std::array<float, 1> bias {p.weights.outputBias}; f(bias); p.weights.outputBias = bias[0];
    f(p.condition.targetScale); f(p.condition.targetOffset);
    f(p.condition.currentScale); f(p.condition.currentOffset);
    f(p.state.hidden); f(p.state.scratch); f(p.input); f(p.output);
}

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: CompKernelReference PE corpus.bin output.bin");
        const auto bytes = reloaded::oracle::readFile(argv[2]);
        if (bytes.empty() || bytes.size() % (words * 4) != 0) throw std::runtime_error("Invalid compressor corpus");
#ifdef COMP_REFERENCE_X86
#if !defined(__x86_64__)
#error x86 oracle requires an x86-64 build
#endif
        static constexpr reloaded::oracle::Region regions[] {
            {0x1405fc400, 1845, true},
            {0x145ce1640, 32, false}, {0x145ce1660, 32, false},
            {0x145ce16a0, 32, false}, {0x145ce16c0, 32, false},
            {0x145ce1700, 32, false}, {0x145ce17a0, 32, false},
            {0x145ce1820, 32, false}, {0x145ce1880, 32, false},
            {0x145ce1960, 32, false}, {0x145ce1bc0, 32, false},
            {0x145ce17c0, 32, false}, {0x145ce1680, 32, false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
#endif
        std::ofstream output(argv[3], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write output");
        for (std::size_t offset = 0; offset < bytes.size(); offset += words * 4) {
            Packet p;
            std::size_t cursor = offset;
            fields(p, [&](auto& a) { std::memcpy(a.data(), bytes.data() + cursor, a.size() * 4); cursor += a.size() * 4; });
            if (cursor != offset + words * 4) throw std::runtime_error("Packet field count mismatch");
#ifdef COMP_REFERENCE_X86
            float* inputs[] {p.input.data()};
            float* outputs[] {p.output.data()};
            float* weights[] {p.weights.inputFirst.data(), p.weights.recurrentFirst.data(),
                p.weights.inputSecond.data(), p.weights.recurrentSecond.data(), p.weights.output.data()};
            struct Bias {float* values; float output; std::uint32_t reserved;} bias{p.weights.biases.data(), p.weights.outputBias, 0};
            float* condition[] {p.condition.targetScale.data(), p.condition.targetOffset.data(),
                p.condition.currentScale.data(), p.condition.currentOffset.data()};
            float* state[] {p.state.hidden.data(), p.state.scratch.data()};
            using Function = void (__attribute__((ms_abi)) *)(void*, void*, void*, void*, void*, void*);
            reinterpret_cast<Function>(0x1405fc400)(inputs, outputs, weights, &bias, condition, state);
#else
            processNetworkBlock32(p.input.data(), p.output.data(), p.weights, p.condition, p.state);
#endif
            fields(p, [&](auto& a) {output.write(reinterpret_cast<const char*>(a.data()), a.size() * 4);});
        }
        if (!output) throw std::runtime_error("Cannot finalize output");
        return 0;
    } catch (const std::exception& e) {std::cerr << e.what() << '\n'; return 1;}
}
