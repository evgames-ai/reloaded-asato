// Private arithmetic oracle for one reviewed EQ leaf and three CRT helpers.
// It is not a PE loader. No entrypoint, imports, TLS, UI or licence code runs.
#include "RecoveredEqLeaf.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>
#include <CommonCrypto/CommonDigest.h>

struct Stage { float z1, z2, wet, wetTarget, wetRemaining, dry, dryTarget, dryRemaining; };
struct Input {
    float coefficients[11][5];
    Stage stages[2][11];
    float samples[2][32];
};
static_assert(sizeof(Stage) == 32 && sizeof(Input) == 1180);

static std::vector<std::uint8_t> read(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot read oracle input");
    const auto size = file.tellg();
    if (size < 0 || size > 150000000) throw std::runtime_error("Input size refused");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), size);
    if (!file) throw std::runtime_error("Truncated input");
    return bytes;
}

#ifdef EQ_REFERENCE_X86
#if !defined(__x86_64__)
#error Oracle mode requires x86-64
#endif
struct Region { std::uint64_t address; std::size_t count; bool code; };
static constexpr Region regions[] {
    { 0x14057c5d0, 734, true }, // complete EQ leaf
    { 0x1403e9550, 9, true }, // original fabs helper
    { 0x1416429a8, 100, true }, // original CRT fmaxf
    { 0x1416464b0, 73, true }, // original float classifier
    { 0x145cdf7a8, 4, false }, // epsilon
    { 0x145cdfba0, 4, false }, // unity
    { 0x145ce1330, 16, false }, // complete SIMD fabs mask
};

class Oracle {
    static constexpr std::uint64_t base = 0x140000000ull;
    static constexpr std::size_t mappingSize = 0x6000000;
    void* memory = MAP_FAILED;
public:
    explicit Oracle(const char* path) {
        const auto pe = read(path);
        if (pe.size() != 100476928) throw std::runtime_error("Unexpected PE size");
        std::array<unsigned char, CC_SHA256_DIGEST_LENGTH> digest {};
        CC_SHA256(pe.data(), static_cast<CC_LONG>(pe.size()), digest.data());
        std::string sha;
        for (const auto byte : digest) {
            sha += "0123456789abcdef"[byte >> 4];
            sha += "0123456789abcdef"[byte & 15];
        }
        if (sha != "a10f0b74171c4e6a000a931a082a215bd3eda245c82aec8aee3f514f41fee661")
            throw std::runtime_error("PE SHA-256 mismatch");
        const auto u16 = [&pe](std::size_t p) {
            std::uint16_t v; std::memcpy(&v, pe.data() + p, 2); return v;
        };
        const auto u32 = [&pe](std::size_t p) {
            std::uint32_t v; std::memcpy(&v, pe.data() + p, 4); return v;
        };
        const auto header = u32(60);
        const auto sectionCount = u16(header + 6);
        const auto firstSection = header + 24 + u16(header + 20);
        const auto fileOffset = [&](const Region& region) -> std::size_t {
            const auto rva = region.address - base;
            for (unsigned i = 0; i < sectionCount; ++i) {
                const auto p = firstSection + 40 * i;
                const auto start = u32(p + 12), size = u32(p + 16), offset = u32(p + 20);
                if (start <= rva && rva + region.count <= start + std::uint64_t(size))
                    return offset + rva - start;
            }
            throw std::runtime_error("Region not file backed");
        };
        memory = mmap(reinterpret_cast<void*>(base), mappingSize, PROT_NONE,
                      MAP_ANON | MAP_PRIVATE, -1, 0);
        if (memory != reinterpret_cast<void*>(base)) {
            if (memory != MAP_FAILED) munmap(memory, mappingSize);
            memory = MAP_FAILED;
            throw std::runtime_error("Original addresses unavailable; no MAP_FIXED used");
        }
        const auto page = std::uint64_t(sysconf(_SC_PAGESIZE));
        for (const auto& region : regions) {
            const auto start = region.address & ~(page - 1);
            const auto end = (region.address + region.count + page - 1) & ~(page - 1);
            if (mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | PROT_WRITE))
                throw std::runtime_error("Cannot prepare oracle region");
            std::memcpy(reinterpret_cast<void*>(region.address), pe.data() + fileOffset(region), region.count);
        }
        for (const auto& region : regions) {
            const auto start = region.address & ~(page - 1);
            const auto end = (region.address + region.count + page - 1) & ~(page - 1);
            if (mprotect(reinterpret_cast<void*>(start), end - start,
                         PROT_READ | (region.code ? PROT_EXEC : 0)))
                throw std::runtime_error("Cannot finalize oracle region");
        }
    }

    ~Oracle() { if (memory != MAP_FAILED) munmap(memory, mappingSize); }

    void process(Input& data) {
        alignas(64) std::array<std::uint8_t, 0x520> state {};
        std::array<std::array<float, 22>, 2> delays {};
        const auto pointer = [&state](std::size_t offset, void* p) {
            std::memcpy(state.data() + offset, &p, sizeof(p));
        };
        pointer(0x508, data.coefficients);
        pointer(0x510, delays[0].data());
        pointer(0x518, delays[1].data());
        const auto setFloat = [&state](std::size_t offset, float value) {
            std::memcpy(state.data() + offset, &value, sizeof(value));
        };
        const auto getFloat = [&state](std::size_t offset) {
            float value; std::memcpy(&value, state.data() + offset, sizeof(value)); return value;
        };
        for (unsigned channel = 0; channel < 2; ++channel)
            for (unsigned section = 0; section < 11; ++section) {
                const auto index = channel * 11u + section;
                const auto& s = data.stages[channel][section];
                delays[channel][section * 2u] = s.z1;
                delays[channel][section * 2u + 1u] = s.z2;
                // Original arrays of 22 twenty-byte smoother states.
                const auto wet = 0x0cu + 20u * index;
                const auto dry = 0x1c4u + 20u * index;
                setFloat(wet + 8, s.wet); setFloat(wet + 12, s.wetTarget);
                setFloat(wet + 16, s.wetRemaining);
                setFloat(dry + 8, s.dry); setFloat(dry + 12, s.dryTarget);
                setFloat(dry + 16, s.dryRemaining);
            }
        using Function = void (__attribute__((ms_abi)) *)(void*, float**);
        const auto leaf = reinterpret_cast<Function>(0x14057c5d0);
        for (unsigned chunk = 0; chunk < 32; chunk += 4) {
            float* samples[] { data.samples[0] + chunk, data.samples[1] + chunk };
            leaf(state.data(), samples);
        }
        for (unsigned channel = 0; channel < 2; ++channel)
            for (unsigned section = 0; section < 11; ++section) {
                const auto index = channel * 11u + section;
                auto& s = data.stages[channel][section];
                s.z1 = delays[channel][section * 2u];
                s.z2 = delays[channel][section * 2u + 1u];
                const auto wet = 0x0cu + 20u * index;
                const auto dry = 0x1c4u + 20u * index;
                s.wet = getFloat(wet + 8); s.wetTarget = getFloat(wet + 12);
                s.wetRemaining = getFloat(wet + 16);
                s.dry = getFloat(dry + 8); s.dryTarget = getFloat(dry + 12);
                s.dryRemaining = getFloat(dry + 16);
            }
    }
};
#endif

static void reconstruction(Input& data) {
    using namespace reloaded::dsp;
    EqCascade11State state;
    for (unsigned section = 0; section < 11; ++section) {
        const auto* c = data.coefficients[section];
        state.coefficients[section] = { c[0], c[1], c[2], c[3], c[4] };
    }
    for (unsigned channel = 0; channel < 2; ++channel)
        for (unsigned section = 0; section < 11; ++section) {
            const auto& s = data.stages[channel][section];
            state.channels[channel][section] = {
                s.z1, s.z2, { s.wet, s.wetTarget, s.wetRemaining },
                { s.dry, s.dryTarget, s.dryRemaining }
            };
        }
    for (unsigned chunk = 0; chunk < 32; chunk += 4)
        processEqCascadeChunk4(data.samples[0] + chunk, data.samples[1] + chunk, state);
    for (unsigned channel = 0; channel < 2; ++channel)
        for (unsigned section = 0; section < 11; ++section) {
            const auto& s = state.channels[channel][section];
            data.stages[channel][section] = {
                s.z1, s.z2, s.wet.current, s.wet.target, s.wet.remainingSamples,
                s.dry.current, s.dry.target, s.dry.remainingSamples
            };
        }
}

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: EqKernelReference PE corpus.bin output.bin");
        const auto corpus = read(argv[2]);
        if (corpus.empty() || corpus.size() % sizeof(Input) || corpus.size() / sizeof(Input) > 100000)
            throw std::runtime_error("Malformed corpus");
        std::ofstream output(argv[3], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write output");
#ifdef EQ_REFERENCE_X86
        Oracle oracle(argv[1]);
#endif
        for (std::size_t offset = 0; offset < corpus.size(); offset += sizeof(Input)) {
            Input input;
            std::memcpy(&input, corpus.data() + offset, sizeof(input));
#ifdef EQ_REFERENCE_X86
            oracle.process(input);
#else
            reconstruction(input);
#endif
            output.write(reinterpret_cast<const char*>(&input), sizeof(input));
        }
        if (!output) throw std::runtime_error("Cannot finalize output");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
