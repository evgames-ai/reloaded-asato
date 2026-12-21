#if defined(__x86_64__)
.text
.p2align 4
.globl _runTapeReaderFragment
_runTapeReaderFragment:
    // System V harness ABI: RDI reader, RSI output. Preserve host nonvolatiles.
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $0x248,%rsp
    leaq 0x20(%rsp),%rbp
    movq %rsi,%r14
    xorl %esi,%esi
    movq (%rdi),%rax
    movq (%rax),%r15
    xorps %xmm8,%xmm8
    movl $0x36aec33e,%eax
    movd %eax,%xmm9
    movl $0x3f800000,%eax
    movd %eax,%xmm10
    movl $0x3a83126f,%eax
    movd %eax,%xmm11
    movabsq $0x14061e840,%rax
    // JMP preserves the original loop's aligned shadow-space contract.
    // A harness-only absolute jump at 14061e95c resumes at this label.
    jmpq *%rax
.globl _finishTapeReaderFragment
_finishTapeReaderFragment:
    vzeroupper
    addq $0x248,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    retq
#endif
