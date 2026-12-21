#if defined(__x86_64__)
.text
.globl _invokeReverbScheduler
.globl _reverbSchedulerContinuation
.p2align 4
_invokeReverbScheduler:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushq %rdi
    pushq %rsi
    subq $0x28, %rsp
    leaq -0x3e0(%rdi), %r13
    xorl %r12d, %r12d
    movabsq $0x14213d33d, %rax
    jmpq *%rax
_reverbSchedulerContinuation:
    addq $0x28, %rsp
    popq %rsi
    popq %rdi
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    retq
#endif
