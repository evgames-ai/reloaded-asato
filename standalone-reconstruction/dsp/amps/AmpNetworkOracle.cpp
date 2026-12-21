#include "RecoveredAmpNetwork.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::amps;
struct CorpusCase {
    NetworkWeights weights;
    NetworkCondition condition;
    NetworkState state;
    std::array<float, 32> samples;
};
static_assert(sizeof(CorpusCase) == 22212);

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: AmpNetworkOracle PE corpus output");
        const auto corpus = reloaded::oracle::readFile(argv[2]);
        if (corpus.empty() || corpus.size() % sizeof(CorpusCase))
            throw std::runtime_error("Malformed corpus");
        std::ofstream output(argv[3], std::ios::binary);
#ifdef AMP_NETWORK_X86
        static constexpr reloaded::oracle::Region regions[] {
            { 0x1405a5360, 2064, true },
            { 0x145ce1640, 0x5a0, false },
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        using Function = void (__attribute__((ms_abi)) *)(float**, float**, void*, void*, void*, void*);
        const auto kernel = reinterpret_cast<Function>(0x1405a5360);
#endif
        for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(CorpusCase)) {
            CorpusCase item;
            std::memcpy(&item, corpus.data() + offset, sizeof(item));
#ifdef AMP_NETWORK_X86
            float* samples = item.samples.data();
            void* weights[] { item.weights.input.data(), item.weights.recurrentFirst.data(),
                             item.weights.inputUpper.data(), item.weights.recurrentUpper.data(),
                             item.weights.output.data() };
            struct Bias { float* pointer; float outputBias; } biases { item.weights.biases.data(), item.weights.outputBias };
            void* condition[] { item.condition.targetScale.data(), item.condition.targetOffset.data(),
                               item.condition.currentScale.data(), item.condition.currentOffset.data() };
            void* state[] { item.state.hidden.data(), item.state.scratch.data() };
            kernel(&samples, &samples, weights, &biases, condition, state);
#else
            processNetworkBlock32(item.samples.data(), item.samples.data(), item.weights,
                                  item.condition, item.state);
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
