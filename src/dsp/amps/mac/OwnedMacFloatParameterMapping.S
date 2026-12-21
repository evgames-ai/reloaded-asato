// SELF-AUTHORED assembly from source text. No copied bytecode, commercial
// addresses, mapper, constructor or private callback is present. OWN16B data:
// min,max,interval,skew. Ordinary system log/exp/powf are the only BL imports.
// Inputs pass the declared OWN finite/width domain guards in the C++ test.
.text
.p2align 2
.globl _ownedMacFloatInverse
_ownedMacFloatInverse:
    stp d8,d9,[sp,#-32]!
    stp x19,x30,[sp,#16]
    mov x19,x0
    fmov s3,#1.0
    fminnm s1,s0,s3
    movi d0,#0
    fmaxnm s0,s1,s0
    ldr s8,[x19,#12]
    fcmp s8,s3
    b.eq LfloatInverseScale
    fcmp s1,#0.0
    b.le LfloatInverseScale
    fcvt d0,s0
    bl _log
    fcvt d1,s8
    fdiv d0,d0,d1
    bl _exp
    fcvt s0,d0
LfloatInverseScale:
    ldp s1,s2,[x19]
    fsub s3,s2,s1
    fmul s0,s3,s0
    ldr s3,[x19,#8]
    fcmp s3,#0.0
    b.le LfloatInverseOffset
    fdiv s0,s0,s3
    frinta s0,s0
    fmul s0,s0,s3
LfloatInverseOffset:
    fadd s0,s0,s1
    fminnm s0,s0,s2
    fmaxnm s0,s1,s0
    ldp x19,x30,[sp,#16]
    ldp d8,d9,[sp],#32
    ret

.p2align 2
.globl _ownedMacFloatForward
_ownedMacFloatForward:
    stp d8,d9,[sp,#-32]!
    stp x19,x30,[sp,#16]
    mov x19,x0
    ldr s2,[x19,#8]
    ldr s1,[x19]
    fcmp s2,#0.0
    b.le LfloatForwardClamp
    fsub s0,s0,s1
    fdiv s0,s0,s2
    frinta s0,s0
    fmadd s0,s0,s2,s1
LfloatForwardClamp:
    ldr s2,[x19,#4]
    fminnm s0,s0,s2
    fmaxnm s0,s1,s0
    fsub s0,s0,s1
    fsub s1,s2,s1
    fdiv s8,s0,s1
    ldr s9,[x19,#12]
    fmov s0,s8
    fmov s1,s9
    bl _powf
    fmov s1,#1.0
    fcmp s9,s1
    fcsel s0,s8,s0,eq
    ldp x19,x30,[sp,#16]
    ldp d8,d9,[sp],#32
    ret

.p2align 2
.globl _ownedMacFloatGate
_ownedMacFloatGate:
    stp d8,d9,[sp,#-48]!
    stp x19,x20,[sp,#16]
    stp x29,x30,[sp,#32]
    add x29,sp,#32
    mov x19,x0
    mov x20,x1
    fmov s9,s0
    fmov s8,s1
    bl _ownedMacFloatForward
    fcmp s0,s8
    b.eq LfloatGateUnchanged
    mov x0,x19
    fmov s0,s8
    bl _ownedMacFloatInverse
    str s0,[x20]
    mov w0,#2
    b LfloatGateReturn
LfloatGateUnchanged:
    str s9,[x20]
    mov w0,#1
LfloatGateReturn:
    ldp x29,x30,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp d8,d9,[sp],#48
    ret
