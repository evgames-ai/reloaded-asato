#include "RecoveredD30Mono.hpp"
#include "RecoveredAmpPower.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace reloaded::dsp;
using namespace reloaded::dsp::amps;
namespace {
unsigned checks = 0;
void require(bool test, const char* message) {
    ++checks; if (!test) throw std::runtime_error(message);
}
std::uint32_t bits(float value) {
    std::uint32_t result; std::memcpy(&result, &value, 4); return result;
}
}
int main() {
    try {
        const D30Controls distinct {0.1f, 0.2f, 0.3f, 0.4f};
        const auto order = distinct.networkOrder();
        require(order[0] == distinct.volume && order[1] == distinct.cut &&
                order[2] == distinct.master && order[3] == distinct.bass,
                "Native parameter binding changed");

        // Frozen independent oracle: original 0x140596270, fresh trained
        // model0, all controls .5, 48kHz, 0dB output, one impulse block.
        // Full corpus/output/hash: d30-reference/mono-golden/provenance.json.
        constexpr std::uint32_t expected[32] {
            0xafb857c9,0xb0a04048,0xb10dd2dd,0xb1365ca2,0xb141e0a8,0xb13583ee,0xb11b1b6d,0xb0f76927,
            0xb0baef1a,0xb0873538,0xb03ca8d6,0xafff5ae3,0xafa85cf5,0xaf590651,0xaf0918f5,0xaeaa22f6,
            0xae4fbf8e,0xadf9f51d,0xad945754,0xad2ddc9d,0xacc960c7,0xac66a92d,0xac02b4e4,0xab92a295,
            0xab22e687,0xaab341c0,0xaa436e37,0xa9d32017,0xa9620728,0xa8efd0a9,0xa87c296e,0xa8036015
        };
        D30MonoState mono;
        prepareD30Mono(48000.f, D30Controls {}, 0.f, mono);
        float samples[32] {1.f};
        processD30MonoBlock32(samples, mono);
        for (unsigned i = 0; i < 32; ++i) require(bits(samples[i]) == expected[i], "Original D30 mono impulse golden changed");
        require(mono.alignment.writeIndex == 32 && mono.alignment.samples[0] == 1.f,
                "Original write-before-read alignment state changed");
        require(mono.outputGain.current == 1.f && mono.polarityGain.current == 1.f,
                "Prepare must reset both output smoothers to target");

        require(bits(d30CompensationDecibels(0.f)) == 0xc22e70a4u, "Compensation first point changed");
        require(std::abs(d30CompensationDecibels(1.f)) < 1e-6f, "Compensation final point changed");
        require(std::abs(d30CompensationDecibels(.5f) + 1.82f) < 1e-6f, "Compensation middle point changed");
        require(pow10ForAudio(0.f) == 1.f && pow10ForAudio(1.f) == 10.f, "Exact base10 identities changed");
        require(bits(conditionerTanh(-0.f)) == 0x80000000u && conditionerTanh(20.f) == 1.f,
                "Conditioner tanh sign/saturation changed");
        for (float x : {0.f, .1f, 1.f, 7.9f, 8.f, 20.f})
            require(bits(networkTanh(-x)) == (bits(networkTanh(x)) ^ 0x80000000u), "Network activation lost odd symmetry");
        require(networkTanh(100.f) == networkTanh(8.f), "Network activation upper clamp changed");

        setD30MonoOutputDecibels(-6.f, mono);
        require(mono.outputGain.remainingSamples == 960.f, "48kHz 20ms ramp quantization changed");
        require(mono.outputGain.target == pow10ForAudio(-6.f * .05f), "Output level conversion changed");
        const float before = mono.outputGain.current;
        processD30MonoBlock32(samples, mono);
        require(mono.outputGain.current < before && mono.outputGain.remainingSamples == 928.f,
                "Output gain transition did not advance one 32-sample block");

        D30State first, second;
        const std::array<float, 4> controls {{.2f, .7f, .8f, .1f}};
        prepareD30(controls, first); second = first;
        float input[32], inplace[32], separate[32];
        for (unsigned i = 0; i < 32; ++i) input[i] = inplace[i] = .01f * std::sin(float(i));
        processD30NeuralBlock32(inplace, inplace, first);
        processD30NeuralBlock32(input, separate, second);
        require(std::memcmp(inplace, separate, sizeof(inplace)) == 0 &&
                std::memcmp(&first, &second, sizeof(first)) == 0, "Network in-place processing aliases state/input");
        prepareD30(controls, second);
        require(second.condition.currentScale[0] == 0.f && second.condition.currentOffset[0] == 0.f,
                "Loader currents must start at zero");
        for (unsigned i = 0; i < 48; ++i)
            require(second.recurrent.hidden[i] == d30ModelData().initialHidden[i], "Initial state table was skipped");

        // Actual trained model across live control/level changes and multiple
        // alignments. This checks sustained finite processing and state reset,
        // supplementing, rather than replacing, bit-exact reference corpora.
        prepareD30Mono(96000.f, D30Controls {}, -12.f, mono);
        mono.alignment.delaySamples = 17;
        for (unsigned block = 0; block < 256; ++block) {
            if (block % 32 == 0) {
                const float position = float(block) / 256.f;
                setD30MonoControls(D30Controls {position, 1.f-position, .7f, .25f+position*.5f}, mono);
                setD30MonoOutputDecibels(-24.f+position*24.f, mono);
            }
            for (unsigned i = 0; i < 32; ++i) samples[i] = .05f * std::sin(float(block*32+i)*.031f);
            processD30MonoBlock32(samples, mono);
            for (float value : samples) require(std::isfinite(value), "Trained D30 path produced nonfinite audio");
        }
        prepareD30Mono(48000.f, D30Controls {}, 0.f, mono);
        require(mono.alignment.writeIndex == 0 && mono.alignment.samples[17] == 0.f,
                "Reprepare leaked alignment history");
        std::cout << checks << " amp checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
