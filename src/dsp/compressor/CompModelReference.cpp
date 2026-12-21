// Private bounded arithmetic oracle; never linked to the application.
#include "RecoveredCompModel.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp::compressor;
static_assert(sizeof(CompModelData) == 4561 * 4);
static_assert(sizeof(CompState) == 512 * 4);
struct CorpusCase {
    CompState state;
    float compression;
    std::array<float, 32> samples;
    std::uint32_t blocks, prepare;
};
static_assert(sizeof(CorpusCase) == 2188);

#ifdef COMP_MODEL_X86
struct RawView {
    alignas(32) std::array<std::uint8_t, 0x140> object {};
    template<class T> void put(unsigned offset, T value) {
        std::memcpy(object.data() + offset, &value, sizeof(value));
    }
    template<class T> T get(unsigned offset) {
        T value; std::memcpy(&value, object.data() + offset, sizeof(value)); return value;
    }
    RawView(CompModelData& model, CompState& state, bool loader = false) {
        put(0x58, model.network.inputFirst.data());
        put(0x60, model.network.recurrentFirst.data());
        put(0x68, model.network.inputSecond.data());
        put(0x70, model.network.recurrentSecond.data());
        put(0x78, model.network.output.data());
        put(0x80, model.network.biases.data()); put(0x88, model.network.outputBias);
        put(0x90, model.scaleMatrix.data()); put(0x98, model.scaleBias.data());
        put(0xa0, model.offsetMatrix.data()); put(0xa8, model.offsetBias.data());
        put(0xb0, state.condition.targetScale.data()); put(0xb8, state.condition.targetOffset.data());
        put(0xc0, state.condition.currentScale.data()); put(0xc8, state.condition.currentOffset.data());
        put(0xd0, loader ? model.initialHidden.data() : state.recurrent.hidden.data());
        put(0xd8, state.recurrent.scratch.data());
        put(0xe0, model.hyperWeights.data()); put(0xe8, model.hyperBias.data());
        put(0xf0, state.hyperScratch.data());
    }
};
#endif

int main(int argc, char** argv) {
    try {
        if (argc != 5) throw std::runtime_error("Usage: CompModelReference PE model|chain corpus output");
        const std::string mode = argv[2];
        const auto corpus = reloaded::oracle::readFile(argv[3]);
        std::ofstream output(argv[4], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write oracle output");
        CompModelData model {};
#ifdef COMP_MODEL_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x1405fa1d0, 4438, true}, {0x1405fb330, 653, true},
            {0x1405fcb70, 686, true},
            {0x1405f73d0, 553, true}, {0x1405fc0e0, 797, true},
            {0x1405fc400, 1845, true}, {0x142191940, 0x110, true},
            {0x141620e00, 400, true},
            {0x14598c610, 0x4740, false}, {0x145ce1640, 0x5a0, false},
            {0x145eca8b0, 8, false}, {0x146243c84, 1, false, true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
        using Init = void (__attribute__((ms_abi)) *)(void*, void*);
        CompState temporary {};
        RawView loader(model, temporary, true);
        reinterpret_cast<Init>(0x1405fa1d0)(nullptr, loader.object.data() + 0x40);
        reinterpret_cast<Init>(0x1405fb330)(nullptr, loader.object.data() + 0xe0);
        model.network.outputBias = loader.get<float>(0x88);
#else
        model = compModelData();
#endif
        if (mode == "model") {
            output.write(reinterpret_cast<const char*>(&model), sizeof(model));
        } else if (mode == "chain") {
            if (corpus.empty() || corpus.size() % sizeof(CorpusCase))
                throw std::runtime_error("Malformed COMP chain corpus");
            for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(CorpusCase)) {
                CorpusCase item;
                std::memcpy(&item, corpus.data() + offset, sizeof(item));
                if (item.blocks > 1024 || item.prepare > 1) throw std::runtime_error("Invalid corpus bounds");
                if (item.prepare) {
                    item.state = CompState {};
                    item.state.recurrent.hidden = model.initialHidden;
                }
#ifdef COMP_MODEL_X86
                RawView view(model, item.state);
                view.put(0xf8, item.compression);
                using Update = void (__attribute__((ms_abi)) *)(void*);
                reinterpret_cast<Update>(0x1405f73d0)(view.object.data());
                std::memcpy(item.state.features.data(), view.object.data() + 0xfc, 64);
                float* samples = item.samples.data();
                using Kernel = void (__attribute__((ms_abi)) *)(float**, float**, void*, void*, void*, void*);
                for (unsigned block = 0; block < item.blocks; ++block)
                    reinterpret_cast<Kernel>(0x1405fc400)(&samples, &samples,
                        view.object.data() + 0x58, view.object.data() + 0x80,
                        view.object.data() + 0xb0, view.object.data() + 0xd0);
#else
                updateCompCondition(item.compression, model, item.state);
                for (unsigned block = 0; block < item.blocks; ++block)
                    processCompNeuralBlock32(item.samples.data(), item.samples.data(), item.state);
#endif
                output.write(reinterpret_cast<const char*>(&item), sizeof(item));
            }
        } else throw std::runtime_error("Unknown mode");
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
