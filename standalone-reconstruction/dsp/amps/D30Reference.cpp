#include "RecoveredD30.hpp"
#include "RecoveredD30Mono.hpp"
#include "RecoveredAmpPower.hpp"
#include "AmpFarLiteralReference.hpp"
#include <iostream>
#if defined(D30_X86) && defined(D30_DIAGNOSTICS)
#include <csignal>
#include <cstdio>
#include <sys/ucontext.h>
static void faultDiagnostic(int signal, siginfo_t* info, void* context) {
    const auto* machine = static_cast<ucontext_t*>(context)->uc_mcontext;
    char buffer[256];
    const int size = std::snprintf(buffer, sizeof(buffer), "signal=%d address=%p rip=%llx rax=%llx rcx=%llx rdx=%llx rsi=%llx rdi=%llx\n",
        signal, info->si_addr, machine->__ss.__rip, machine->__ss.__rax,
        machine->__ss.__rcx, machine->__ss.__rdx, machine->__ss.__rsi, machine->__ss.__rdi);
    write(2, buffer, size); _exit(128 + signal);
}
#endif

using namespace reloaded::dsp::amps;
static_assert(sizeof(D30ModelData) == 14657 * 4);
static_assert(sizeof(D30State) == 1376 * 4);
struct CorpusCase {
    D30State state;
    std::array<float, 4> controls;
    std::array<float, 32> samples;
    std::uint32_t blocks, prepare;
};
static_assert(sizeof(CorpusCase) == 5656);
struct MonoCase {
    D30MonoState state;
    std::array<float, 32> samples;
    std::uint32_t blocks, prepare;
};
static_assert(sizeof(D30MonoState) == 6084 && sizeof(MonoCase) == 6220);

#ifdef D30_X86
struct RawView {
    alignas(32) std::array<std::uint8_t, 0x210> object {};
    template<class T> void put(unsigned offset, T value) {
        std::memcpy(object.data() + offset, &value, sizeof(value));
    }
    template<class T> T get(unsigned offset) {
        T value; std::memcpy(&value, object.data() + offset, sizeof(value)); return value;
    }
    RawView(D30ModelData& model, D30State& state, bool loader = false) {
        put(0x118, model.network.input.data());
        put(0x120, model.network.recurrentFirst.data());
        put(0x128, model.network.inputUpper.data());
        put(0x130, model.network.recurrentUpper.data());
        put(0x138, model.network.output.data());
        put(0x140, model.network.biases.data());
        put(0x148, model.network.outputBias);
        put(0x150, model.scaleMatrix.data()); put(0x158, model.scaleBias.data());
        put(0x160, model.offsetMatrix.data()); put(0x168, model.offsetBias.data());
        put(0x170, state.condition.targetScale.data()); put(0x178, state.condition.targetOffset.data());
        put(0x180, state.condition.currentScale.data()); put(0x188, state.condition.currentOffset.data());
        put(0x190, loader ? model.initialHidden.data() : state.recurrent.hidden.data());
        put(0x198, state.recurrent.scratch.data());
        put(0x1a0, model.hyperWeights.data()); put(0x1a8, model.hyperBias.data());
        put(0x1b0, state.hyperScratch.data());
    }
};
#endif

int main(int argc, char** argv) {
    try {
#if defined(D30_X86) && defined(D30_DIAGNOSTICS)
        struct sigaction action {}; action.sa_sigaction = faultDiagnostic;
        action.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &action, nullptr);
#endif
        if (argc != 5) throw std::runtime_error("Usage: D30Reference PE model|chain|tanh corpus output");
        const std::string mode = argv[2];
        const auto corpus = reloaded::oracle::readFile(argv[3]);
        std::ofstream output(argv[4], std::ios::binary);
        D30ModelData model {};
#ifdef D30_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x140599c30, 5719, true}, {0x14059b290, 685, true},
            {0x1405a63c0, 846, true}, {0x1405a4ff0, 877, true},
            {0x140591900, 553, true}, {0x1405a5360, 2064, true},
            {0x142191940, 0x110, true}, {0x141620e00, 0xcc, true},
            {0x145946b50, 0xdb40, false}, {0x1459708e0, 0x9c0, false},
            {0x145ce1640, 0x5a0, false}, {0x145eca8b0, 8, false},
            {0x146243c84, 1, false, true},
            {0x140596270, 0x467, true}, {0x140596d60, 1566, true},
            {0x140596ab0, 675, true}, {0x14213f380, 0xae, true},
            {0x140581f40, 382, true}, {0x1403e9550, 9, true},
            {0x1416429a8, 100, true}, {0x1416464b0, 73, true},
            {0x145cdf7a8, 4, false}, {0x145cdf7e0, 4, false},
            {0x145cdf870, 4, false}, {0x145cdfba0, 4, false},
            {0x145ce0338, 4, false}, {0x145ce1330, 16, false},
            {0x1405918b0, 0x40, true}, {0x1405961e0, 129, true},
            {0x145cdf880, 4, false}, {0x145ce0278, 4, false},
            {0x141644c60, 0x1a6, true}, {0x141645120, 0x3b, true},
            {0x141645190, 8, true}, {0x141645200, 0x1a, true},
            {0x14530b4b4, 48, false}, {0x14530b540, 64, false},
            {0x14530b780, 8, false}, {0x145311010, 8, false},
            {0x145310c10, 512, false}, {0x14624559c, 4, false, true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
        using Init = void (__attribute__((ms_abi)) *)(void*, void*);
        D30State temporary {};
        RawView loader(model, temporary, true);
        reinterpret_cast<Init>(0x140599c30)(nullptr, loader.object.data() + 0x100);
        reinterpret_cast<Init>(0x14059b290)(nullptr, loader.object.data() + 0x1a0);
        model.network.outputBias = loader.get<float>(0x148);
#else
        model = d30ModelData();
#endif
        if (mode == "model") {
            output.write(reinterpret_cast<const char*>(&model), sizeof(model));
        } else if (mode == "tanh") {
            if (corpus.size() % 16) throw std::runtime_error("Malformed tanh corpus");
            for (std::size_t offset = 0; offset < corpus.size(); offset += 16) {
                alignas(16) float input[4]; std::memcpy(input, corpus.data() + offset, 16);
#ifdef D30_X86
                using Vec = float __attribute__((vector_size(16)));
                using Tanh = Vec (__attribute__((ms_abi)) *)(Vec);
                Vec vector; std::memcpy(&vector, input, 16);
                vector = reinterpret_cast<Tanh>(0x142191940)(vector);
                std::memcpy(input, &vector, 16);
#else
                for (auto& value : input) value = conditionerTanh(value);
#endif
                output.write(reinterpret_cast<const char*>(input), 16);
            }
        } else if (mode == "mono") {
            if (corpus.empty() || corpus.size() % sizeof(MonoCase)) throw std::runtime_error("Malformed mono corpus");
            for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(MonoCase)) {
                MonoCase item; std::memcpy(&item, corpus.data() + offset, sizeof(item));
                if (item.blocks > 1024 || item.prepare > 1 || item.state.alignment.writeIndex >= 128)
                    throw std::runtime_error("Invalid mono corpus bounds");
                if (item.prepare) {
                    item.state.neural = D30State {};
                    item.state.neural.recurrent.hidden = model.initialHidden;
                    item.state.alignment.samples.fill(0.0f); item.state.alignment.writeIndex = 0;
                    reloaded::dsp::resetGainToTarget(item.state.outputGain);
                    reloaded::dsp::resetGainToTarget(item.state.polarityGain);
                }
#ifdef D30_X86
                alignas(32) std::array<std::uint8_t, 0x3000> inner {};
                RawView view(model, item.state.neural);
                std::memcpy(inner.data() + 0x270, view.object.data(), view.object.size());
                const auto put = [&](unsigned at, auto value) { std::memcpy(inner.data() + at, &value, sizeof(value)); };
                const auto gain = [&](unsigned at, const reloaded::dsp::GainState& value,
                                      const reloaded::dsp::GainTiming& timing) {
                    put(at, timing.sampleRate); put(at + 4, timing.smoothingMilliseconds);
                    put(at + 8, value.current); put(at + 12, value.target); put(at + 16, value.remainingSamples);
                };
                std::memcpy(inner.data() + 0x428, item.state.controls.data(), 16);
                std::memcpy(inner.data() + 0x438, item.state.neural.features.data(), 64);
                // Constructor 0x140591dd0's paired x/y table, transcribed
                // separately from the portable interpolation implementation.
                const std::uint32_t curve[] {0,0xc22e70a4,0x3dcccccd,0xc207999a,
                    0x3e4ccccd,0xc12c28f6,0x3e99999a,0xc09570a4,0x3ecccccd,0xc02eb852,
                    0x3f000000,0xbfe8f5c3,0x3f19999a,0xbf6b851f,0x3f333333,0xbea8f5c3,
                    0x3f4ccccd,0xbcf5c28f,0x3f666666,0xbe0f5c29,0x3f800000,0};
                std::memcpy(inner.data() + 0x478, curve, sizeof(curve));
                using Control = void (__attribute__((ms_abi)) *)(void*, float);
                reinterpret_cast<Control>(0x1405918b0)(inner.data() + 0x270, item.state.controls[2]);
                using Power = float (__attribute__((ms_abi)) *)(float, float);
                put(0x518, reinterpret_cast<Power>(0x141644c60)(10.f, -.75f));
                put(0x268, reinterpret_cast<Power>(0x141644c60)(10.f, .05f));
                gain(0x200, item.state.outputGain, item.state.outputTiming);
                gain(0x214, item.state.polarityGain, item.state.polarityTiming);
                const reloaded::dsp::GainTiming clock {};
                gain(0x28c8, {1.f,1.f,0.f}, clock);
                gain(0x28dc, {0.f,0.f,0.f}, clock);
                gain(0x28f0, {0.f,0.f,0.f}, clock);
                put(0x2914, item.state.alignment.delaySamples); put(0x2920, item.state.alignment.writeIndex);
                std::memcpy(inner.data() + 0x292c, item.state.alignment.samples.data(), 512);
                float* channel = item.samples.data();
                using Process = void (__attribute__((ms_abi)) *)(void*, float**);
                for (unsigned block = 0; block < item.blocks; ++block)
                    reinterpret_cast<Process>(0x140596270)(inner.data(), &channel);
                std::memcpy(item.state.neural.features.data(), inner.data() + 0x438, 64);
                std::memcpy(&item.state.compensationGain, inner.data() + 0x4d0, 4);
                std::memcpy(&item.state.outputGain, inner.data() + 0x208, 12);
                std::memcpy(&item.state.polarityGain, inner.data() + 0x21c, 12);
                std::memcpy(&item.state.alignment.writeIndex, inner.data() + 0x2920, 4);
                std::memcpy(item.state.alignment.samples.data(), inner.data() + 0x292c, 512);
#else
                setD30MonoControls(item.state.controls, item.state);
                for (unsigned block = 0; block < item.blocks; ++block)
                    processD30MonoBlock32(item.samples.data(), item.state);
#endif
                output.write(reinterpret_cast<const char*>(&item), sizeof(item));
            }
        } else if (mode == "chain") {
            if (corpus.empty() || corpus.size() % sizeof(CorpusCase)) throw std::runtime_error("Malformed chain corpus");
            for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(CorpusCase)) {
                CorpusCase item; std::memcpy(&item, corpus.data() + offset, sizeof(item));
                if (item.blocks > 1024 || item.prepare > 1) throw std::runtime_error("Invalid corpus bounds");
                if (item.prepare) {
                    item.state = D30State {};
                    item.state.recurrent.hidden = model.initialHidden;
                }
#ifdef D30_X86
                RawView view(model, item.state);
                std::memcpy(view.object.data() + 0x1b8, item.controls.data(), 16);
                using Update = void (__attribute__((ms_abi)) *)(void*);
                reinterpret_cast<Update>(0x140591900)(view.object.data());
                std::memcpy(item.state.features.data(), view.object.data() + 0x1c8, 64);
                float* samples = item.samples.data();
                using Kernel = void (__attribute__((ms_abi)) *)(float**, float**, void*, void*, void*, void*);
                for (unsigned block = 0; block < item.blocks; ++block)
                    reinterpret_cast<Kernel>(0x1405a5360)(&samples, &samples,
                        view.object.data() + 0x118, view.object.data() + 0x140,
                        view.object.data() + 0x170, view.object.data() + 0x190);
#else
                updateD30Condition(item.controls, model, item.state);
                for (unsigned block = 0; block < item.blocks; ++block)
                    processD30NeuralBlock32(item.samples.data(), item.samples.data(), item.state);
#endif
                output.write(reinterpret_cast<const char*>(&item), sizeof(item));
            }
        } else throw std::runtime_error("Unknown mode");
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
