#if defined(__x86_64__)
.text
.globl _invokeDoublerPrepare
.globl _doublerPrepareContinuation
.p2align 4
_invokeDoublerPrepare:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushq %rdi
    pushq %rsi
    subq $0x28, %rsp
    movq %rdi, %rax
    movq %rsi, %rdi
    leaq -0x2c0(%rax), %rsi
    vxorps %xmm8, %xmm8, %xmm8
    movabsq $0x140600810, %rax
    jmpq *%rax
_doublerPrepareContinuation:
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
