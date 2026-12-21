#pragma once
#include <cstdint>

namespace reloaded::dsp::eq::mac {
// The source ARM64 prepare/process dispatch enables FZ and restores the caller's
// FPCR. Keep this adapter local to the qualified Mac EQ, leaving other kernels'
// independent profiles intact. Numeric leaf APIs themselves inherit FPCR.
class EqFpScope {
public:
    EqFpScope() noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
        asm volatile("mrs %0, fpcr" : "=r"(saved) :: "memory");
        const auto next=saved|std::uint64_t(1u<<24);
        asm volatile("msr fpcr, %0" :: "r"(next) : "memory");
#endif
    }
    ~EqFpScope() noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
        asm volatile("msr fpcr, %0" :: "r"(saved) : "memory");
#endif
    }
    EqFpScope(const EqFpScope&)=delete;
    EqFpScope& operator=(const EqFpScope&)=delete;
private:
    std::uint64_t saved=0;
};
}
