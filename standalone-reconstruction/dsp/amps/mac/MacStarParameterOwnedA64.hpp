#pragma once
#include <cstdint>

// OWNED textual A64 transcriptions for comparison. No source binary bytes,
// address calls, commercial objects/callbacks, imports or original execution.
// Raw storage is OWNED 64B; owner bytes18..27 are neither read nor executed.
namespace ownedStarReference {

__attribute__((noinline)) inline void target(void* raw,float value) noexcept {
    float old,denominator;
    std::uint32_t changed,dirty,steps,mode;
    asm volatile(
        "ldr %s[old], [%[raw], #0x28]\n"
        "fcmp %s[old], %s[value]\n"
        "cset %w[changed], ne\n"
        "ldrb %w[dirty], [%[raw], #0x2c]\n"
        "ldr %w[steps], [%[raw], #0x30]\n"
        "orr %w[dirty], %w[dirty], %w[changed]\n"
        "strb %w[dirty], [%[raw], #0x2c]\n"
        "cbz %w[dirty], 2f\n"
        "cbz %w[steps], 3f\n"
        "ldr %w[mode], [%[raw]]\n"
        "cbnz %w[mode], 1f\n"
        "str %w[steps], [%[raw], #0x34]\n"
        "1: str %s[value], [%[raw], #0x28]\n"
        "ldr %s[old], [%[raw], #0x3c]\n"
        "b 4f\n"
        "2: str %s[value], [%[raw], #0x28]\n"
        "ldr %s[old], [%[raw], #0x3c]\n"
        "cbz %w[steps], 5f\n"
        "4: ucvtf %s[den], %w[steps]\n"
        "b 6f\n"
        "3: str %s[value], [%[raw], #0x28]\n"
        "ldr %s[old], [%[raw], #0x3c]\n"
        "5: fmov %s[den], #1.0\n"
        "6: fsub %s[value], %s[value], %s[old]\n"
        "fdiv %s[value], %s[value], %s[den]\n"
        "str %s[value], [%[raw], #0x38]\n"
        :[value] "+&w"(value),[old] "=&w"(old),[den] "=&w"(denominator),
         [changed] "=&r"(changed),[dirty] "=&r"(dirty),[steps] "=&r"(steps),[mode] "=&r"(mode)
        :[raw] "r"(raw):"cc","memory");
}

__attribute__((noinline)) inline bool tick(void* raw,float& output,bool callbackPresent,
                                         std::uint32_t forceFlags=0) noexcept {
    std::uint32_t emitted,dirty,mode,remaining;
    float value,increment;
    const std::uint32_t callback=callbackPresent?1u:0u;
    asm volatile(
        "mov %w[emitted], #0\n"
        "cbz %w[callback], 4f\n"
        "tbnz %w[force], #0, 2f\n"
        "ldrb %w[dirty], [%[raw], #0x2c]\n"
        "cbz %w[dirty], 4f\n"
        "ldr %w[mode], [%[raw]]\n"
        "cbnz %w[mode], 2f\n"
        "ldr %w[remaining], [%[raw], #0x34]\n"
        "cbz %w[remaining], 2f\n"
        "ldr %s[increment], [%[raw], #0x38]\n"
        "ldr %s[value], [%[raw], #0x3c]\n"
        "fadd %s[value], %s[value], %s[increment]\n"
        "str %s[value], [%[raw], #0x3c]\n"
        "sub %w[remaining], %w[remaining], #1\n"
        "str %w[remaining], [%[raw], #0x34]\n"
        "b 3f\n"
        "2: ldr %s[value], [%[raw], #0x28]\n"
        "str %s[value], [%[raw], #0x3c]\n"
        "strb wzr, [%[raw], #0x2c]\n"
        "str wzr, [%[raw], #0x34]\n"
        "3: str %s[value], [%[out]]\n"
        "mov %w[emitted], #1\n"
        "4:\n"
        :[emitted] "=&r"(emitted),[dirty] "=&r"(dirty),[mode] "=&r"(mode),
         [remaining] "=&r"(remaining),[value] "=&w"(value),[increment] "=&w"(increment)
        :[raw] "r"(raw),[out] "r"(&output),[callback] "r"(callback),[force] "r"(forceFlags)
        :"cc","memory");
    return emitted!=0;
}

// Independent owned loop over11 source-static points. Search and numeric
// branch order follow16c58a8..16c59a0, including below0/above1 behavior.
__attribute__((noinline)) inline float master(float value,const float* points) noexcept {
    std::uintptr_t cursor,count;float upper,x0,y0,y1;
    asm volatile(
        "mov %[cursor], %[base]\n"
        "mov %[count], #1\n"
        "1: ldr %s[upper], [%[cursor], #8]\n"
        "fcmp %s[upper], %s[value]\n"
        "b.ge 2f\n"
        "add %[cursor], %[cursor], #8\n"
        "add %[count], %[count], #1\n"
        "cmp %[count], #11\n"
        "b.lo 1b\n"
        "ldr %s[value], [%[cursor], #4]\n"
        "b 3f\n"
        "2: ldp %s[x0], %s[y0], [%[cursor]]\n"
        "ldr %s[y1], [%[cursor], #12]\n"
        "fsub %s[upper], %s[upper], %s[x0]\n"
        "fsub %s[y1], %s[y1], %s[y0]\n"
        "fsub %s[value], %s[value], %s[x0]\n"
        "fmul %s[value], %s[y1], %s[value]\n"
        "fdiv %s[value], %s[value], %s[upper]\n"
        "fadd %s[value], %s[value], %s[y0]\n"
        "3:\n"
        :[value] "+&w"(value),[cursor] "=&r"(cursor),[count] "=&r"(count),
         [upper] "=&w"(upper),[x0] "=&w"(x0),[y0] "=&w"(y0),[y1] "=&w"(y1)
        :[base] "r"(points):"cc","memory");
    return value;
}
} // namespace ownedStarReference
