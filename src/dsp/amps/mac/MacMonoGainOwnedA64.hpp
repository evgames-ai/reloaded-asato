#pragma once
#include <cstdint>
#include <cstring>

// Test-only OWNED textual arithmetic transcription. No target bytes/address
// calls/objects. A loop expresses the source's31 chained FMADDs; legal state
// and audio are disjoint, so coefficient/audio interleaving has the same values.
// Original opcode ordering of FPSR flags is not claimed.
namespace ownedMacMonoGain {
__attribute__((noinline)) inline void process(float* samples,float* semanticState3) noexcept {
    float current,target,remaining,delta,next,gain,sample;
    std::uintptr_t offset;
    const float epsilon=0x1.4f8b58p-17f,thirtyTwo=32.f,inverse32=.03125f,zero=0.f,minus32=-32.f;
    asm volatile(
        "ldp %s[current], %s[target], [%[state]]\n"
        "fabd %s[delta], %s[target], %s[current]\n"
        "fcmp %s[delta], %s[eps]\n"
        "b.le 3f\n"
        "ldr %s[remaining], [%[state], #8]\n"
        "fcmp %s[remaining], #0.0\n"
        "b.le 3f\n"
        "fsub %s[delta], %s[target], %s[current]\n"
        "fmul %s[delta], %s[delta], %s[thirtyTwo]\n"
        "fdiv %s[delta], %s[delta], %s[remaining]\n"
        "fadd %s[next], %s[current], %s[delta]\n"
        "fmov %s[gain], %s[current]\n"
        "mov %[offset], #0\n"
        "1: ldr %s[sample], [%[audio], %[offset]]\n"
        "fmul %s[sample], %s[sample], %s[gain]\n"
        "str %s[sample], [%[audio], %[offset]]\n"
        "add %[offset], %[offset], #4\n"
        "cmp %[offset], #128\n"
        "b.eq 2f\n"
        "fmadd %s[gain], %s[delta], %s[inverse32], %s[gain]\n"
        "b 1b\n"
        "2: fadd %s[remaining], %s[remaining], %s[minus32]\n"
        "fmaxnm %s[remaining], %s[remaining], %s[zero]\n"
        "str %s[remaining], [%[state], #8]\n"
        "str %s[next], [%[state]]\n"
        "b 5f\n"
        "3: str %s[target], [%[state]]\n"
        "str wzr, [%[state], #8]\n"
        "mov %[offset], #0\n"
        "4: ldr %s[sample], [%[audio], %[offset]]\n"
        "fmul %s[sample], %s[sample], %s[target]\n"
        "str %s[sample], [%[audio], %[offset]]\n"
        "add %[offset], %[offset], #4\n"
        "cmp %[offset], #128\n"
        "b.ne 4b\n"
        "5:\n"
        :[current] "=&w"(current),[target] "=&w"(target),[remaining] "=&w"(remaining),
         [delta] "=&w"(delta),[next] "=&w"(next),[gain] "=&w"(gain),[sample] "=&w"(sample),[offset] "=&r"(offset)
        :[state] "r"(semanticState3),[audio] "r"(samples),[eps] "w"(epsilon),[thirtyTwo] "w"(thirtyTwo),
         [inverse32] "w"(inverse32),[zero] "w"(zero),[minus32] "w"(minus32):"cc","memory");
}
} // namespace ownedMacMonoGain
