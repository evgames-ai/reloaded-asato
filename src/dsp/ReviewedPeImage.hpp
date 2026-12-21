#pragma once

// Infrastructure for private, explicitly bounded arithmetic oracles only.
// Never maps imports, startup or other executable regions implicitly.
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>
#include <CommonCrypto/CommonDigest.h>

namespace reloaded::oracle {

inline std::vector<std::uint8_t> readFile(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot read oracle input");
    const auto size = file.tellg();
    if (size < 0 || size > 150000000) throw std::runtime_error("Input size refused");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0); file.read(reinterpret_cast<char*>(bytes.data()), size);
    if (!file) throw std::runtime_error("Truncated input");
    return bytes;
}

struct Region {
    std::uint64_t address;
    std::size_t count;
    bool code;
    bool uninitializedZero = false;
};

class ReviewedPeImage {
    static constexpr std::uint64_t base = 0x140000000ull;
    static constexpr std::size_t mappingSize = 0x6400000;
    void* memory = MAP_FAILED;
public:
    ReviewedPeImage(const char* path, const Region* regions, std::size_t regionCount) {
        const auto pe = readFile(path);
        if (pe.size() != 100476928) throw std::runtime_error("Unexpected PE size");
        std::array<unsigned char, CC_SHA256_DIGEST_LENGTH> digest {};
        CC_SHA256(pe.data(), static_cast<CC_LONG>(pe.size()), digest.data());
        std::string sha;
        for (auto byte : digest) {
            sha += "0123456789abcdef"[byte >> 4]; sha += "0123456789abcdef"[byte & 15];
        }
        if (sha != "a10f0b74171c4e6a000a931a082a215bd3eda245c82aec8aee3f514f41fee661")
            throw std::runtime_error("Unexpected PE SHA-256");
        const auto u16 = [&pe](std::size_t p) {
            std::uint16_t v; std::memcpy(&v, pe.data() + p, 2); return v;
        };
        const auto u32 = [&pe](std::size_t p) {
            std::uint32_t v; std::memcpy(&v, pe.data() + p, 4); return v;
        };
        const auto header = u32(60), first = header + 24 + u16(header + 20);
        const auto fileOffset = [&](const Region& r) -> std::size_t {
            const auto rva = r.address - base;
            for (unsigned i = 0; i < u16(header + 6); ++i) {
                const auto p = first + 40 * i;
                const auto start = u32(p + 12), raw = u32(p + 16), offset = u32(p + 20);
                const auto virtualSize = u32(p + 8);
                if (r.uninitializedZero) {
                    if (start + std::uint64_t(raw) <= rva && rva + r.count <= start + std::uint64_t(virtualSize))
                        return 0;
                } else if (start <= rva && rva + r.count <= start + std::uint64_t(raw)) {
                    return offset + rva - start;
                }
            }
            throw std::runtime_error("Region not backed as declared");
        };
        memory = mmap(reinterpret_cast<void*>(base), mappingSize, PROT_NONE,
                      MAP_ANON | MAP_PRIVATE, -1, 0);
        if (memory != reinterpret_cast<void*>(base)) {
            if (memory != MAP_FAILED) munmap(memory, mappingSize);
            memory = MAP_FAILED;
            throw std::runtime_error("Original addresses occupied; no MAP_FIXED attempted");
        }
        const auto page = std::uint64_t(sysconf(_SC_PAGESIZE));
        for (std::size_t i = 0; i < regionCount; ++i) {
            const auto& r = regions[i];
            if (r.address < base || r.count > mappingSize || r.address - base > mappingSize - r.count)
                throw std::runtime_error("Region exceeds private reservation");
            const auto offset = fileOffset(r);
            const auto start = r.address & ~(page - 1);
            const auto end = (r.address + r.count + page - 1) & ~(page - 1);
            if (mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | PROT_WRITE))
                throw std::runtime_error("Cannot prepare region");
            if (r.uninitializedZero) std::memset(reinterpret_cast<void*>(r.address), 0, r.count);
            else std::memcpy(reinterpret_cast<void*>(r.address), pe.data() + offset, r.count);
        }
        for (std::size_t i = 0; i < regionCount; ++i) {
            const auto& r = regions[i];
            const auto start = r.address & ~(page - 1);
            const auto end = (r.address + r.count + page - 1) & ~(page - 1);
            if (mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | (r.code ? PROT_EXEC : 0)))
                throw std::runtime_error("Cannot finalize region");
        }
    }
    ~ReviewedPeImage() { if (memory != MAP_FAILED) munmap(memory, mappingSize); }
    ReviewedPeImage(const ReviewedPeImage&) = delete;
    ReviewedPeImage& operator=(const ReviewedPeImage&) = delete;
};

} // namespace reloaded::oracle
