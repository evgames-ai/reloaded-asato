// Executes a reviewed constant-copy prefix plus a call-free constant-copy routine.
// The first prefix ends with a guarded, unmapped tail target: state reset is not
// needed for the weight export and is never executed. Original code is unchanged.
// No constructor,
// allocator, PE entry, import, exception handler or protection routine is called.
#include "../ReviewedPeImage.hpp"
#include "RecoveredDriveRecurrent.hpp"
#include <iostream>
#include <cstdio>
#include <csignal>
#include <sys/ucontext.h>
#include <csetjmp>

#if !defined(__x86_64__)
#error This extraction oracle requires the x86-64 build through Rosetta
#endif

static sigjmp_buf extractionCheckpoint;
static volatile sig_atomic_t guardedTailSeen = 0;

int main(int argc, char** argv) {
    struct sigaction action {};
    action.sa_flags = SA_SIGINFO;
    action.sa_sigaction = [](int signal, siginfo_t* info, void* context) {
        const auto* c = static_cast<ucontext_t*>(context);
        if (c->uc_mcontext->__ss.__rip == 0x14058a1a0 && info->si_addr == reinterpret_cast<void*>(0x14058a1a0)) {
            guardedTailSeen = 1;
            siglongjmp(extractionCheckpoint,1);
        }
        std::fprintf(stderr, "Extraction fault signal=%d address=%p rip=%llx rax=%llx rcx=%llx rdx=%llx r11=%llx r14=%llx\n",
            signal, info->si_addr, c->uc_mcontext->__ss.__rip, c->uc_mcontext->__ss.__rax,
            c->uc_mcontext->__ss.__rcx, c->uc_mcontext->__ss.__rdx, c->uc_mcontext->__ss.__r11, c->uc_mcontext->__ss.__r14);
        _exit(128+signal);
    };
    sigaction(SIGBUS,&action,nullptr); sigaction(SIGSEGV,&action,nullptr);
    try {
        // The first path names the reference PE image. The second is the
        // output file for the extracted Protein weights.
        if (argc != 3) throw std::runtime_error("Expected PE output-weight-blob");
        constexpr reloaded::oracle::Region regions[] {
            { 0x140587750, 5186, true }, { 0x140588ba0, 1124, true },
            { 0x1459236f0, 0xc920, false },
        };
        reloaded::oracle::ReviewedPeImage image(argv[1], regions, std::size(regions));
        alignas(64) std::array<std::uint8_t, 0x1c0> object {};
        alignas(64) std::array<std::uint8_t, 0xb0a0> memory {};
        std::array<float, 2112> conditionerWeights {};
        std::array<float, 96> conditionerBiases {};
        std::array<float, 64> conditionerScratch {};
        auto pointer = [&](unsigned offset, void* p) { std::memcpy(object.data()+offset, &p, sizeof(p)); };
        // Pointer layout independently taken from 140586760 / 1405867a1; memory is owned C++.
        constexpr unsigned slots[] { 0x98,0xa0,0xa8,0xb0,0xb8,0xc0,0xd0,0xd8,0xe0,0xe8,0xf0,0xf8,0x100,0x108,0x110,0x118 };
        constexpr unsigned offsets[] { 0,0x60,0x360,0x960,0xf60,0xf80,0x11c0,0x59c0,0x5c00,0xa400,0xa640,0xa880,0xaac0,0xad00,0xaf40,0xafa0 };
        for (unsigned i=0; i<std::size(slots); ++i) pointer(slots[i], memory.data()+offsets[i]);
        pointer(0x120, conditionerWeights.data()); pointer(0x128, conditionerBiases.data());
        pointer(0x130, conditionerScratch.data());
        using Function = void (__attribute__((ms_abi)) *)(void*, void*);
        if (sigsetjmp(extractionCheckpoint,1) == 0)
            reinterpret_cast<Function>(0x140587750)(nullptr, object.data()+0x80);
        if (!guardedTailSeen) throw std::runtime_error("Expected guarded copy-prefix termination was not observed");
        reinterpret_cast<Function>(0x140588ba0)(nullptr, object.data()+0x120);
        std::ofstream output(argv[2], std::ios::binary);
        if (!output) throw std::runtime_error("Cannot create weight file");
        auto write = [&](const void* p, unsigned count) { output.write(static_cast<const char*>(p), count); };
        write(memory.data(),0x60); write(memory.data()+0x60,0x300);
        write(memory.data()+0x360,0x600); write(memory.data()+0x960,0x600);
        write(memory.data()+0xf60,32); write(memory.data()+0xf80,576); write(object.data()+0xc8,4);
        write(conditionerWeights.data(),sizeof(conditionerWeights)); write(conditionerBiases.data(),sizeof(conditionerBiases));
        write(memory.data()+0x11c0,0x4800); write(memory.data()+0x5c00,0x4800);
        write(memory.data()+0x59c0,0x240); write(memory.data()+0xa400,0x240);
        if (!output) throw std::runtime_error("Cannot finalize weight file");
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
