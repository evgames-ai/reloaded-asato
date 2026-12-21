#pragma once
#include "../ReviewedPeImage.hpp"
// Same172 read-only bytes reviewed for the shared memcpy leaf by timefx.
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
