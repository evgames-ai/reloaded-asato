#pragma once
#include "../ReviewedPeImage.hpp"

namespace reloaded::oracle {
// Supplemental literal-only page for the reviewed SIMD CRT tanh. Construct
// after ReviewedPeImage has verified the pinned PE SHA. The source has a
// sparse image and moves this read-only table to _RDATA at RVA 0xafea000.
class AmpFarLiteralReference {
    void* memory = MAP_FAILED;
public:
    explicit AmpFarLiteralReference(const char* path) {
        const auto pe = readFile(path);
        constexpr auto address = std::uintptr_t(0x14afea000);
        constexpr std::size_t pageSize = 4096, rawOffset = 100401664, rawSize = 1536;
        if (sysconf(_SC_PAGESIZE) != pageSize || pe.size() != 100476928)
            throw std::runtime_error("Unexpected reference page/source size");
        memory = mmap(reinterpret_cast<void*>(address), pageSize, PROT_NONE,
                      MAP_ANON | MAP_PRIVATE, -1, 0);
        if (memory != reinterpret_cast<void*>(address)) {
            if (memory != MAP_FAILED) munmap(memory, pageSize);
            memory = MAP_FAILED;
            throw std::runtime_error("Far literal page occupied; no MAP_FIXED attempted");
        }
        if (mprotect(memory, pageSize, PROT_READ | PROT_WRITE))
            throw std::runtime_error("Cannot prepare far literal page");
        std::memcpy(memory, pe.data() + rawOffset, rawSize);
        if (mprotect(memory, pageSize, PROT_READ))
            throw std::runtime_error("Cannot protect far literal page");
    }
    ~AmpFarLiteralReference() { if (memory != MAP_FAILED) munmap(memory, 4096); }
    AmpFarLiteralReference(const AmpFarLiteralReference&) = delete;
    AmpFarLiteralReference& operator=(const AmpFarLiteralReference&) = delete;
};
}
