#pragma once
#include <cstdint>

namespace reloaded::dsp {
// Normal Mac float dispatch enables FZ and restores the caller. Use this
// adapter only around numerics qualified for that mode; leaves inherit FPCR.
class NativeMacFpScope {
public:
    NativeMacFpScope() noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
        asm volatile("mrs %0, fpcr":"=r"(saved)::"memory");
        const auto mode=saved|std::uint64_t(1u<<24);
        asm volatile("msr fpcr, %0"::"r"(mode):"memory");
#endif
    }
    ~NativeMacFpScope() noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
        asm volatile("msr fpcr, %0"::"r"(saved):"memory");
#endif
    }
    NativeMacFpScope(const NativeMacFpScope&)=delete;
    NativeMacFpScope& operator=(const NativeMacFpScope&)=delete;
private:
    std::uint64_t saved=0;
};
}
