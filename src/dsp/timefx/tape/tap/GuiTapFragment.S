#if defined(__x86_64__)
// Private SysV adapter. No original prologue/opaque predicates are executed.
// Inputs: RDI=nativeGUIstate72, RSI=timestampMs, RDX=deltaMs, RCX=newCount1..8.
// The original numerical suffix expects RSI=state,R12=newCount,R13=delta,
// R15=0 and two scratch-frame slots. Original calls retain MSshadow space.
.text
.globl _guiTapOriginalNumerical
.globl _guiTapOriginalNumericalReturn
_guiTapOriginalNumerical:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $0x188,%rsp
    leaq 0xa0(%rsp),%rbp
    movq %rsi,0x7f(%rbp)
    movq %rdi,%rsi
    movq %rdx,%r13
    movq %rcx,%r12
    movq %rcx,-0x59(%rbp)
    xorl %r15d,%r15d
    movabsq $0x141af9eaf,%rax
    jmpq *%rax
_guiTapOriginalNumericalReturn:
    addq $0x188,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    retq

.globl _guiTapOriginalBpm
.globl _guiTapOriginalBpmReturn
_guiTapOriginalBpm:
    pushq %rbp
    pushq %rbx
    pushq %r14
    subq $0x80,%rsp
    leaq 0x20(%rsp),%rbp
    movq %rsp,%rbx
    xorl %ecx,%ecx
    xorl %r8d,%r8d
    movabsq $0x141af6842,%rax
    jmpq *%rax
_guiTapOriginalBpmReturn:
    movaps %xmm7,%xmm0
    addq $0x80,%rsp
    popq %r14
    popq %rbx
    popq %rbp
    retq

.globl _guiTapOriginalHasEstimate
.globl _guiTapOriginalHasEstimateReturn
_guiTapOriginalHasEstimate:
    pushq %r12
    movq %rdi,%r12
    movabsq $0x141af8bc6,%rax
    jmpq *%rax
_guiTapOriginalHasEstimateReturn:
    popq %r12
    retq
#endif
