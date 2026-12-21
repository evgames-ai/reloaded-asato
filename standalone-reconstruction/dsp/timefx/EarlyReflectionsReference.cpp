#include "RecoveredEarlyReflections.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

#if defined(TIMEFX_REFERENCE_X86)
#include "../ReviewedPeImage.hpp"
#include <xmmintrin.h>

// Original memcpy uses absolute-image-base-relative jump tables in the PE's
// distant _RDATA section. Only these 172 reviewed read-only bytes are added;
// this reservation never replaces an existing mapping and contains no code.
class MemcpyTables {
    void* memory = MAP_FAILED;
    std::size_t size = 0;
public:
    explicit MemcpyTables(const char* path) {
        const auto bytes = reloaded::oracle::readFile(path);
        constexpr std::uintptr_t address = 0x14afea000ull;
        constexpr std::size_t fileOffset = 0x5fc0200;
        constexpr std::size_t count = 0xac;
        const auto page = std::size_t(sysconf(_SC_PAGESIZE));
        const auto start = address & ~(page - 1);
        size = ((address + count + page - 1) & ~(page - 1)) - start;
        memory = mmap(reinterpret_cast<void*>(start), size, PROT_READ | PROT_WRITE,
                      MAP_ANON | MAP_PRIVATE, -1, 0);
        if (memory != reinterpret_cast<void*>(start)) {
            if (memory != MAP_FAILED) munmap(memory, size);
            memory = MAP_FAILED;
            throw std::runtime_error("Memcpy table address occupied; no MAP_FIXED attempted");
        }
        std::memcpy(reinterpret_cast<void*>(address), bytes.data() + fileOffset, count);
        if (mprotect(memory, size, PROT_READ))
            throw std::runtime_error("Cannot protect memcpy tables");
    }
    ~MemcpyTables() { if (memory != MAP_FAILED) munmap(memory, size); }
};
#endif

namespace {
using namespace reloaded::dsp::timefx;
constexpr std::array<char, 8> magic { 'N','D','S','P','E','R','0','1' };

template<class T> void read(std::istream& in, T& item) {
    in.read(reinterpret_cast<char*>(&item), sizeof(item));
    if (!in) throw std::runtime_error("Truncated case");
}
template<class T> void write(std::ostream& out, const T& item) {
    out.write(reinterpret_cast<const char*>(&item), sizeof(item));
    if (!out) throw std::runtime_error("Cannot write output");
}

void validate(const EarlyReflectionsState& state) {
    const auto& pre = state.predelay;
    if (pre.writeIndex >= earlyRingSize || pre.activeHead > 1 || pre.pending > 1)
        throw std::runtime_error("Predelay state outside reviewed domain");
    for (const auto& gain : pre.gains) {
        if (!(gain.sampleRate >= 8000 && gain.sampleRate <= 192000
              && gain.smoothingMilliseconds >= 0.01f && gain.smoothingMilliseconds <= 1000
              && std::isfinite(gain.current) && std::isfinite(gain.target)
              && std::isfinite(gain.remainingSamples)))
            throw std::runtime_error("Smoother outside reviewed finite domain");
    }
    if (state.taps.writeLeft > earlyRingSize || state.taps.writeRight > earlyRingSize)
        throw std::runtime_error("Tap write index outside reviewed domain");
    for (unsigned i = 0; i < earlyTapCount; ++i)
        if (state.taps.readLeft[i] > earlyRingSize || state.taps.readRight[i] > earlyRingSize
            || !std::isfinite(state.taps.gainLeft[i]) || !std::isfinite(state.taps.gainRight[i]))
            throw std::runtime_error("Tap state outside reviewed domain: tap=" + std::to_string(i)
                                     + " left=" + std::to_string(state.taps.readLeft[i])
                                     + " right=" + std::to_string(state.taps.readRight[i])
                                     + " gainL=" + std::to_string(state.taps.gainLeft[i])
                                     + " gainR=" + std::to_string(state.taps.gainRight[i]));
    for (const auto* ring : { &pre.ring, &state.taps.ringLeft, &state.taps.ringRight })
        for (float sample : *ring)
            if (!std::isfinite(sample)) throw std::runtime_error("Nonfinite ring sample refused");
}

struct GuardedState {
    std::array<std::uint8_t, 64> before;
    EarlyReflectionsState value;
    std::array<std::uint8_t, 64> after;
    GuardedState() { before.fill(0xa5); after.fill(0x5a); }
    void check() const {
        if (!std::all_of(before.begin(), before.end(), [](auto x) { return x == 0xa5; })
            || !std::all_of(after.begin(), after.end(), [](auto x) { return x == 0x5a; }))
            throw std::runtime_error("State canary changed");
    }
};
struct Block { std::array<float, 32> left, right; };
static_assert(sizeof(Block) == 256);
struct GuardedBlock {
    std::array<std::uint8_t, 64> before;
    Block value;
    std::array<std::uint8_t, 64> after;
    GuardedBlock() { before.fill(0xa6); after.fill(0x6a); }
    void check() const {
        if (!std::all_of(before.begin(), before.end(), [](auto x) { return x == 0xa6; })
            || !std::all_of(after.begin(), after.end(), [](auto x) { return x == 0x6a; }))
            throw std::runtime_error("Audio canary changed");
    }
};
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: early-reference PE cases.bin output.bin");
#if defined(TIMEFX_REFERENCE_X86)
        using reloaded::oracle::Region;
        const Region regions[] {
            {0x14058bb30, 796, true}, {0x1406251b0, 2251, true},
            {0x140624820, 1089, true}, {0x140581f40, 382, true},
            {0x1403e9550, 9, true}, {0x1416429a8, 100, true},
            {0x1416464b0, 73, true}, {0x14057ed70, 136, true},
            {0x1403e9630, 11, true}, {0x14044f710, 5, true},
            {0x142194558, 101, true}, {0x1416463d8, 213, true},
            {0x142193f14, 577, true}, {0x141620750, 0x587, true},
            {0x142180490, 1159, true}, {0x140624c70, 1338, true},
            {0x140625ae0, 143, true}, {0x141620e00, 400, true},
            {0x14058bae0, 51, true}, {0x140625a80, 96, true},
            {0x145ce0df0, 16, false}, {0x145ce0cc0, 16, false},
            {0x145cdfa54, 4, false}, {0x145cdf994, 4, false},
            {0x145cdf7a8, 4, false}, {0x145ce0338, 4, false},
            {0x145cdf870, 4, false}, {0x145ce1330, 16, false},
            {0x145cdf7e0, 4, false}, {0x145ce02d4, 4, false},
            {0x145cdfba0, 4, false}, {0x145ce062c, 4, false},
            {0x14530bdc8, 32, false}, {0x14530bde8, 16, false},
            {0x145ce1350, 16, false}, {0x145eca8a0, 4, false},
            {0x145ce0f70, 16, false},
            {0x145ce1a20, 128, false}, {0x145ce1740, 64, false},
            {0x145ce1b60, 64, false}, {0x145cdf96c, 4, false},
            {0x145cdfd18, 4, false}, {0x145cdfc30, 4, false},
            {0x145eca8b0, 8, false}, {0x146243c84, 4, false, true}
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        MemcpyTables tables(argv[1]);
        using Entry = void (__attribute__((ms_abi)) *)(EarlyReflectionsState*, float**);
        const auto entry = reinterpret_cast<Entry>(0x14058bb30ull);
        using Prepare = void (__attribute__((ms_abi)) *)(void*, float, float);
        const auto prepare = reinterpret_cast<Prepare>(0x142180490ull);
        using Update = void (__attribute__((ms_abi)) *)(EarlyReflectionsState*, float);
        const auto update = reinterpret_cast<Update>(0x14058bae0ull);
        std::cerr << "raw-x86_64-ms_abi mxcsr=" << _mm_getcsr() << '\n';
#else
#if defined(__aarch64__)
        std::uint64_t fpcr; asm volatile("mrs %0, fpcr" : "=r"(fpcr));
        std::cerr << "portable-arm64 fpcr=" << fpcr << '\n';
#endif
#endif
        std::ifstream in(argv[2], std::ios::binary);
        std::ofstream out(argv[3], std::ios::binary);
        if (!in || !out) throw std::runtime_error("Cannot open case/output file");
        std::array<char, 8> actualMagic;
        read(in, actualMagic);
        if (actualMagic != magic) throw std::runtime_error("Unknown case magic");
        std::uint32_t cases; read(in, cases);
        if (cases == 0 || cases > 512) throw std::runtime_error("Case count refused");
        write(out, magic); write(out, cases);
        std::uint64_t totalBlocks = 0;
        for (unsigned n = 0; n < cases; ++n) {
            std::uint32_t blocks, kind; read(in, blocks); read(in, kind);
            if (blocks == 0 || blocks > 32768 || kind > 4)
                throw std::runtime_error("Block count/kind refused");
            auto state = std::make_unique<GuardedState>();
            read(in, state->value); validate(state->value);
            if (kind >= 1 && kind <= 3) {
                const float rate = state->value.sampleRate, delay = state->value.tapScale;
                if (!(rate >= 8000 && rate <= 96000 && delay >= 0 && delay <= 1000))
                    throw std::runtime_error("Prepare arguments outside reviewed domain");
#if defined(TIMEFX_REFERENCE_X86)
                prepare(&state->value.sampleRate, rate, delay);
#else
                if (!prepareEarlyReflections(state->value, rate, delay))
                    throw std::runtime_error("Native prepare rejected valid arguments");
#endif
                state->check();
                try { validate(state->value); }
                catch (...) { std::cerr << "after-prepare case=" << n << " rate=" << rate << " delay=" << delay << '\n'; throw; }
            }
            if (kind == 4) {
                const float delay = state->value.tapScale;
                if (!(delay >= 0 && delay <= 1000
                      && state->value.predelay.sampleRate >= 8000
                      && state->value.predelay.sampleRate <= 96000))
                    throw std::runtime_error("Update arguments outside reviewed domain");
#if defined(TIMEFX_REFERENCE_X86)
                update(&state->value, delay);
#else
                if (!setEarlyPredelayMilliseconds(state->value, delay))
                    throw std::runtime_error("Native update rejected valid arguments");
#endif
                state->check(); validate(state->value);
            }
            std::vector<Block> outputs(blocks);
            std::uint32_t blockNumber = 0;
            for (auto& output : outputs) {
                GuardedBlock block; read(in, block.value);
                for (float x : block.value.left) if (!std::isfinite(x)) throw std::runtime_error("Input nonfinite");
                for (float x : block.value.right) if (!std::isfinite(x)) throw std::runtime_error("Input nonfinite");
                if (kind == 3) {
                    constexpr std::uint32_t when[] { 0,1,129,151,255,257,511,513,769 };
                    constexpr float delays[] { 1,20,40,5,1000,30,0,3,80 };
                    for (unsigned change = 0; change < std::size(when); ++change) {
                        if (blockNumber != when[change]) continue;
#if defined(TIMEFX_REFERENCE_X86)
                        update(&state->value, delays[change]);
#else
                        if (!setEarlyPredelayMilliseconds(state->value, delays[change]))
                            throw std::runtime_error("Native stream update rejected valid arguments");
#endif
                    }
                }
#if defined(TIMEFX_REFERENCE_X86)
                float* channels[] { block.value.left.data(), block.value.right.data() };
                if (kind != 2 && kind != 4) entry(&state->value, channels);
#else
                if (kind != 2 && kind != 4) processEarlyReflectionsBlock32(block.value.left.data(), block.value.right.data(), state->value);
#endif
                state->check(); block.check();
                output = block.value;
                ++blockNumber;
            }
            validate(state->value);
            write(out, blocks); write(out, kind); write(out, state->value);
            for (const auto& output : outputs) write(out, output);
            totalBlocks += blocks;
        }
        if (in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("Trailing case bytes");
        std::cerr << "cases=" << cases << " blocks=" << totalBlocks << " canaries=unchanged\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 1;
    }
}
