#include "RecoveredCompModel.hpp"
#include "RecoveredCompFilters.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
#include "CompTestGolden.inc"
std::uint32_t bits(float value) { std::uint32_t result; std::memcpy(&result, &value, 4); return result; }
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
}

int main() {
    try {
        using namespace reloaded::dsp::compressor;
        CompState state;
        prepareComp(0.01f, state);
        std::array<float, 32> audio {};
        audio[0] = 1.0f;
        processCompNeuralBlock32(audio.data(), audio.data(), state);
        for (unsigned i = 0; i < 32; ++i)
            require(bits(audio[i]) == compGoldenAudio[i], "Trained COMP differs from original impulse golden");
        std::array<std::uint32_t, 512> stateWords;
        static_assert(sizeof(stateWords) == sizeof(state));
        std::memcpy(stateWords.data(), &state, sizeof(state));
        require(stateWords == compGoldenState, "Full trained COMP state differs from original golden");

        CompState quiet, changed;
        prepareComp(0.0f, quiet); prepareComp(1.0f, changed);
        require(quiet.condition.targetScale != changed.condition.targetScale,
                "Compression control did not change trained targets");
        for (unsigned block = 0; block < 256; ++block) {
            for (unsigned i = 0; i < 32; ++i) audio[i] = 0.02f * std::sin(float(block * 32 + i) * 0.029f);
            auto alternate = audio;
            processCompNeuralBlock32(audio.data(), audio.data(), quiet);
            processCompNeuralBlock32(alternate.data(), alternate.data(), changed);
            require(std::all_of(audio.begin(), audio.end(), [](float x) {return std::isfinite(x);}), "Non-finite COMP continuation");
            require(std::all_of(alternate.begin(), alternate.end(), [](float x) {return std::isfinite(x);}), "Non-finite COMP control extreme");
            if (block == 128) updateCompCondition(0.75f, compModelData(), quiet);
        }
        Biquad32State passthrough;
        std::array<float, 32> simple;
        for (unsigned i = 0; i < 32; ++i) simple[i] = float(i) / 32.0f;
        const auto original = simple;
        processCompBiquadBlock32(simple.data(), passthrough);
        require(simple == original, "Unity filter changed finite samples");
        Tone32State tone;
        std::array<float, 32> separate {};
        processCompToneBlock32(simple.data(), separate.data(), tone);
        require(separate == simple, "Unity tone filter changed samples");
        std::cout << "PASS: original full-state COMP golden, control extremes, continuation and filter boundaries\n";
        return 0;
    } catch (const std::exception& error) {std::cerr << error.what() << '\n'; return 1;}
}
