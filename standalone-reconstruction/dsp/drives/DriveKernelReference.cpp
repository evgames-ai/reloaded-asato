// Private, reviewed arithmetic oracle only. Does not load a Windows application,
// import table, allocator, PACE module or any startup/licence code.
#include "RecoveredDriveRecurrent.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::drives;
struct Packet { RecurrentWeights weights; RecurrentState state; std::array<float, 32> samples; };
static_assert(sizeof(RecurrentWeights) == 4548 && sizeof(RecurrentState) == 2400 && sizeof(Packet) == 7076);

#ifdef DRIVE_REFERENCE_X86
#if !defined(__x86_64__)
#error Reference requires x86-64
#endif
constexpr reloaded::oracle::Region regions[] {
    { 0x140584440, 1992, true },
    { 0x145ce1640, 32, false }, { 0x145ce1660, 32, false },
    { 0x145ce1680, 32, false }, { 0x145ce16a0, 32, false },
    { 0x145ce16c0, 32, false }, { 0x145ce1700, 32, false },
    { 0x145ce17a0, 32, false }, { 0x145ce17c0, 32, false },
    { 0x145ce1820, 32, false }, { 0x145ce1880, 32, false },
    { 0x145ce1960, 32, false }, { 0x145ce1bc0, 32, false },
};
static void reference(Packet& packet) {
    std::array<float*, 5> weights { packet.weights.input.data(), packet.weights.recurrentFirst.data(),
        packet.weights.inputHigher.data(), packet.weights.recurrentHigher.data(), packet.weights.output.data() };
    struct BiasDescriptor { float* data; float output; std::uint32_t padding = 0; } biases { packet.weights.biases.data(), packet.weights.outputBias };
    std::array<float*, 4> conditioning { packet.state.targetScale.data(), packet.state.targetBias.data(), packet.state.scale.data(), packet.state.bias.data() };
    alignas(32) std::array<float, 64> scratch {};
    std::array<float*, 2> hidden { packet.state.hidden.data(), scratch.data() };
    float* audio[] { packet.samples.data() };
    using Function = void (__attribute__((ms_abi)) *)(float**, float**, float**, void*, float**, float**);
    reinterpret_cast<Function>(0x140584440)(audio, audio, weights.data(), &biases, conditioning.data(), hidden.data());
}
#endif

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: DriveKernelReference PE corpus output");
        const auto bytes = reloaded::oracle::readFile(argv[2]);
        if (bytes.empty() || bytes.size() % sizeof(Packet) != 0 || bytes.size()/sizeof(Packet) > 10000)
            throw std::runtime_error("Invalid drive corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
#endif
        std::ofstream output(argv[3], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write output");
        for (std::size_t offset = 0; offset < bytes.size(); offset += sizeof(Packet)) {
            Packet packet;
            std::memcpy(&packet, bytes.data()+offset, sizeof(packet));
#ifdef DRIVE_REFERENCE_X86
            reference(packet);
#else
            processRecurrentBlock32(packet.samples.data(), packet.weights, packet.state);
#endif
            output.write(reinterpret_cast<const char*>(&packet), sizeof(packet));
        }
        if (!output) throw std::runtime_error("Cannot finalize output");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
