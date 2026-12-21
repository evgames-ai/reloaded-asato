// Independent OWN gate-major math, no shipped opcodes/addresses/objects.
// x0=input32,x1=output32,x2=13pointer table,w3=layers1/2 (test-owned contract).
// Table:input,recFirst,inputUpper,recUpper,output,biases,outputBias,
// targetScale,targetOffset,currentScale,currentOffset,hidden48,scratch128.
.text
.p2align 2
.globl _ownedMacLeadPath0NetworkReference
_ownedMacLeadPath0NetworkReference:
    stp x29,x30,[sp,#-112]!
    mov x29,sp
    stp x19,x20,[sp,#16]
    stp x21,x22,[sp,#32]
    stp x23,x24,[sp,#48]
    stp x25,x26,[sp,#64]
    stp x27,x28,[sp,#80]
    str w3,[sp,#96]
    mov x19,x0
    mov x20,x1
    mov x21,x2
    ldr x22,[x21,#96]
    ldr x23,[x21,#88]
    mov x24,#0
Lpath0NetworkFrame:
    mov w0,#0x126f
    movk w0,#0x3a83,lsl #16
    dup v0.4s,w0
    ldp x0,x1,[x21,#56]
    ldp x2,x3,[x21,#72]
    ldr w28,[sp,#96]
    mov w27,#384
    mul w28,w28,w27
    mov x26,#0
Lpath0NetworkSmooth:
    ldr q1,[x0,x26]
    ldr q2,[x2,x26]
    ldr q3,[x1,x26]
    ldr q4,[x3,x26]
    fsub v1.4s,v1.4s,v2.4s
    fsub v3.4s,v3.4s,v4.4s
    fmla v2.4s,v0.4s,v1.4s
    fmla v4.4s,v0.4s,v3.4s
    str q2,[x2,x26]
    str q4,[x3,x26]
    add x26,x26,#16
    cmp x26,x28
    b.ne Lpath0NetworkSmooth
    mov x25,#0
Lpath0NetworkLayer:
    mov x0,#384
    mul x28,x25,x0
    ldr x0,[x21,#40]
    add x0,x0,x28
    mov x26,#0
Lpath0NetworkBias:
    ldr q0,[x0,x26]
    str q0,[x22,x26]
    add x26,x26,#16
    cmp x26,#384
    b.ne Lpath0NetworkBias
    // Gate-major accumulators vs production's neuron-major traversal.
    mov x26,#0
Lpath0NetworkGate:
    lsl x28,x26,#2
    ldr q0,[x22,x28]
    add x0,x22,#192
    ldr q1,[x0,x28]
    cbnz x25,Lpath0NetworkGateUpper
    ldr x0,[x21]
    ldr q3,[x0,x28]
    ldr s2,[x19,x24,lsl #2]
    fmla v0.4s,v3.4s,v2.s[0]
Lpath0NetworkGateUpper:
    mov x27,#0
Lpath0NetworkNeuron:
    lsl x0,x25,#4
    add x0,x0,x27
    ldr s2,[x23,x0,lsl #2]
    mov x0,#48
    madd x0,x27,x0,x26
    cbz x25,Lpath0NetworkFirstRecurrent
    sub x1,x25,#1
    mov x2,#768
    madd x0,x1,x2,x0
    ldr x1,[x21,#24]
    add x1,x1,x0,lsl #2
    ldr q3,[x1]
    ldr x1,[x21,#16]
    add x1,x1,x0,lsl #2
    ldr q5,[x1]
    sub x1,x25,#1
    lsl x1,x1,#4
    add x1,x1,x27
    ldr s4,[x23,x1,lsl #2]
    fmla v0.4s,v5.4s,v4.s[0]
    b Lpath0NetworkRecurrent
Lpath0NetworkFirstRecurrent:
    ldr x1,[x21,#8]
    add x1,x1,x0,lsl #2
    ldr q3,[x1]
Lpath0NetworkRecurrent:
    fmla v1.4s,v3.4s,v2.s[0]
    add x27,x27,#1
    cmp x27,#16
    b.ne Lpath0NetworkNeuron
    str q0,[x22,x28]
    add x0,x22,#192
    str q1,[x0,x28]
    add x26,x26,#4
    cmp x26,#48
    b.ne Lpath0NetworkGate
    mov x0,#384
    mul x28,x25,x0
    ldp x0,x1,[x21,#72]
    add x0,x0,x28
    add x1,x1,x28
    mov x26,#0
Lpath0NetworkCondition:
    ldr q0,[x22,x26]
    ldr q1,[x0,x26]
    ldr q2,[x1,x26]
    fmla v2.4s,v1.4s,v0.4s
    str q2,[x22,x26]
    add x26,x26,#16
    cmp x26,#384
    b.ne Lpath0NetworkCondition
    mov x26,#0
Lpath0NetworkGates:
    lsl x28,x26,#2
    ldr q0,[x22,x28]
    add x0,x22,#192
    ldr q1,[x0,x28]
    fadd v0.4s,v1.4s,v0.4s
    bl Lpath0NetworkSigmoid
    add x0,x22,#384
    str q0,[x0,x28]
    add x26,x26,#4
    cmp x26,#32
    b.ne Lpath0NetworkGates
    mov x26,#0
Lpath0NetworkHidden:
    lsl x28,x26,#2
    add x0,x22,#128
    ldr q0,[x0,x28]
    add x0,x22,#320
    ldr q1,[x0,x28]
    add x0,x22,#384
    ldr q2,[x0,x28]
    fmla v0.4s,v1.4s,v2.4s
    lsl x0,x25,#6
    add x0,x0,x28
    ldr q16,[x23,x0]
    add x1,x22,#448
    ldr q17,[x1,x28]
    bl Lpath0NetworkCandidate
    lsl x0,x25,#6
    add x0,x0,x28
    str q0,[x23,x0]
    add x26,x26,#4
    cmp x26,#16
    b.ne Lpath0NetworkHidden
    add x25,x25,#1
    ldr w0,[sp,#96]
    cmp w25,w0
    b.ne Lpath0NetworkLayer
    sub x0,x0,#1
    add x1,x23,x0,lsl #6
    ldr x0,[x21,#32]
    ldp q0,q1,[x0]
    ldp q2,q3,[x0,#32]
    ldp q4,q5,[x1]
    ldp q6,q7,[x1,#32]
    fmul v0.4s,v4.4s,v0.4s
    fmul v1.4s,v5.4s,v1.4s
    fmul v2.4s,v6.4s,v2.4s
    fmul v3.4s,v7.4s,v3.4s
    faddp v0.4s,v0.4s,v0.4s
    faddp s0,v0.2s
    ldr x0,[x21,#48]
    ldr s4,[x0]
    fadd s0,s0,s4
    faddp v1.4s,v1.4s,v1.4s
    faddp s1,v1.2s
    faddp v2.4s,v2.4s,v2.4s
    faddp s2,v2.2s
    fadd s1,s1,s2
    fadd s0,s0,s1
    faddp v3.4s,v3.4s,v3.4s
    faddp s3,v3.2s
    fadd s0,s3,s0
    str s0,[x20,x24,lsl #2]
    add x24,x24,#1
    cmp x24,#32
    b.ne Lpath0NetworkFrame
    ldp x27,x28,[sp,#80]
    ldp x25,x26,[sp,#64]
    ldp x23,x24,[sp,#48]
    ldp x21,x22,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp x29,x30,[sp],#112
    ret

// Helpers preserve loop GPRs, use only caller-saved SIMD registers.
.macro path0NetworkClamp
    fmov v7.4s,#-8.0
    fmax v0.4s,v0.4s,v7.4s
    fmov v7.4s,#8.0
    fmin v0.4s,v0.4s,v7.4s
.endm
.macro path0NetworkRational
    fmul v1.4s,v0.4s,v0.4s
    adrp x0,Lpath0NetworkCoefficients@PAGE
    add x0,x0,Lpath0NetworkCoefficients@PAGEOFF
    ld1r {v2.4s},[x0],#4
    ld1r {v4.4s},[x0],#4
    fmla v4.4s,v2.4s,v1.4s
    ld1r {v2.4s},[x0],#4
    fmla v2.4s,v1.4s,v4.4s
    ld1r {v4.4s},[x0],#4
    fmla v4.4s,v1.4s,v2.4s
    ld1r {v2.4s},[x0],#4
    ld1r {v3.4s},[x0],#4
    fmla v3.4s,v2.4s,v1.4s
    ld1r {v2.4s},[x0],#4
    fmla v2.4s,v1.4s,v3.4s
    fmov v3.4s,#1.0
    fmla v3.4s,v1.4s,v2.4s
    frecpe v5.4s,v3.4s
    frecps v6.4s,v3.4s,v5.4s
    fmul v5.4s,v6.4s,v5.4s
    frecps v6.4s,v3.4s,v5.4s
.endm
Lpath0NetworkSigmoid:
    fmov v7.4s,#0.5
    fmul v0.4s,v0.4s,v7.4s
    path0NetworkClamp
    path0NetworkRational
    fmov v7.4s,#0.5
    fmul v0.4s,v0.4s,v7.4s
    fmul v0.4s,v0.4s,v5.4s
    fmul v0.4s,v6.4s,v0.4s
    fmla v7.4s,v4.4s,v0.4s
    mov v0.16b,v7.16b
    ret
Lpath0NetworkCandidate:
    path0NetworkClamp
    path0NetworkRational
    fmul v0.4s,v0.4s,v5.4s
    fmul v0.4s,v6.4s,v0.4s
    fneg v18.4s,v16.4s
    fmla v18.4s,v4.4s,v0.4s
    fmov v19.4s,#1.0
    fsub v19.4s,v19.4s,v17.4s
    fmla v16.4s,v19.4s,v18.4s
    mov v0.16b,v16.16b
    ret
.section __TEXT,__const
.p2align 2
Lpath0NetworkCoefficients:
    .long 0x36616fad,0x3b0cc353,0x3df8e2a6,0x3f7fff38
    .long 0x3906fbc3,0x3ca7961c,0x3ee8de5c
