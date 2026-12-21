// Independently authored OWN numeric reference. No commercial image, Source
// ABI, addresses, copied executable payload, loader or Original-runtime calls.
// x0=input32, x1=output32, x2=OWN pointer table, s0=explicit conditionStep.
// Table: input,recFirst,inputHigher,recHigher,output,biases,outputBias,
//        targetScale,targetBias,currentScale,currentBias,hidden24,scratch64.
.text
.p2align 2
.globl _ownedMacLeadPath1NetworkReference
_ownedMacLeadPath1NetworkReference:
    stp x29,x30,[sp,#-112]!
    mov x29,sp
    stp x19,x20,[sp,#16]
    stp x21,x22,[sp,#32]
    stp x23,x24,[sp,#48]
    stp x25,x26,[sp,#64]
    stp x27,x28,[sp,#80]
    str s0,[sp,#96]
    mov x19,x0
    mov x20,x1
    mov x21,x2
    ldr x22,[x21,#96]
    ldr x23,[x21,#88]
    mov x24,#0
Lpath1Frame:
    ldr s0,[sp,#96]
    dup v0.4s,v0.s[0]
    ldp x0,x1,[x21,#56]
    ldp x2,x3,[x21,#72]
    mov x26,#0
Lpath1Smooth:
    ldr q1,[x0,x26]
    ldr q2,[x2,x26]
    ldr q3,[x1,x26]
    ldr q4,[x3,x26]
    fsub v1.4s,v1.4s,v2.4s
    fsub v3.4s,v3.4s,v4.4s
    fmla v2.4s,v1.4s,v0.4s
    fmla v4.4s,v3.4s,v0.4s
    str q2,[x2,x26]
    str q4,[x3,x26]
    add x26,x26,#16
    cmp x26,#576
    b.ne Lpath1Smooth
    mov x25,#0
Lpath1Layer:
    mov x0,#192
    mul x28,x25,x0
    ldr x0,[x21,#40]
    add x0,x0,x28
    mov x26,#0
Lpath1Bias:
    ldr q0,[x0,x26]
    str q0,[x22,x26]
    add x26,x26,#16
    cmp x26,#192
    b.ne Lpath1Bias
    // Gate-major traversal differs from the production neuron-major loop.
    mov x26,#0
Lpath1Gate:
    lsl x28,x26,#2
    ldr q0,[x22,x28]
    add x0,x22,#96
    ldr q1,[x0,x28]
    cbnz x25,Lpath1GateUpper
    ldr x0,[x21]
    ldr q3,[x0,x28]
    ldr s2,[x19,x24,lsl #2]
    fmla v0.4s,v3.4s,v2.s[0]
Lpath1GateUpper:
    mov x27,#0
Lpath1Neuron:
    lsl x0,x25,#3
    add x0,x0,x27
    ldr s2,[x23,x0,lsl #2]
    mov x0,#24
    madd x0,x27,x0,x26
    cbz x25,Lpath1FirstRecurrent
    sub x1,x25,#1
    mov x2,#192
    madd x0,x1,x2,x0
    ldr x1,[x21,#24]
    add x1,x1,x0,lsl #2
    ldr q3,[x1]
    ldr x1,[x21,#16]
    add x1,x1,x0,lsl #2
    ldr q5,[x1]
    sub x1,x25,#1
    lsl x1,x1,#3
    add x1,x1,x27
    ldr s4,[x23,x1,lsl #2]
    fmla v0.4s,v5.4s,v4.s[0]
    b Lpath1Recurrent
Lpath1FirstRecurrent:
    ldr x1,[x21,#8]
    add x1,x1,x0,lsl #2
    ldr q3,[x1]
Lpath1Recurrent:
    fmla v1.4s,v3.4s,v2.s[0]
    add x27,x27,#1
    cmp x27,#8
    b.ne Lpath1Neuron
    str q0,[x22,x28]
    add x0,x22,#96
    str q1,[x0,x28]
    add x26,x26,#4
    cmp x26,#24
    b.ne Lpath1Gate
    mov x0,#192
    mul x28,x25,x0
    ldp x0,x1,[x21,#72]
    add x0,x0,x28
    add x1,x1,x28
    mov x26,#0
Lpath1Condition:
    ldr q0,[x22,x26]
    ldr q1,[x0,x26]
    ldr q2,[x1,x26]
    fmla v2.4s,v1.4s,v0.4s
    str q2,[x22,x26]
    add x26,x26,#16
    cmp x26,#192
    b.ne Lpath1Condition
    mov x26,#0
Lpath1Gates:
    lsl x28,x26,#2
    ldr q0,[x22,x28]
    add x0,x22,#96
    ldr q1,[x0,x28]
    fadd v0.4s,v1.4s,v0.4s
    bl Lpath1Sigmoid
    add x0,x22,#192
    str q0,[x0,x28]
    add x26,x26,#4
    cmp x26,#16
    b.ne Lpath1Gates
    mov x26,#0
Lpath1Hidden:
    lsl x28,x26,#2
    add x0,x22,#64
    ldr q0,[x0,x28]
    add x0,x22,#160
    ldr q1,[x0,x28]
    add x0,x22,#192
    ldr q2,[x0,x28]
    fmla v0.4s,v1.4s,v2.4s
    lsl x0,x25,#5
    add x0,x0,x28
    ldr q16,[x23,x0]
    add x1,x22,#224
    ldr q17,[x1,x28]
    bl Lpath1Candidate
    lsl x0,x25,#5
    add x0,x0,x28
    str q0,[x23,x0]
    add x26,x26,#4
    cmp x26,#8
    b.ne Lpath1Hidden
    add x25,x25,#1
    cmp x25,#3
    b.ne Lpath1Layer
    ldr x0,[x21,#32]
    ldp q0,q1,[x0]
    ldp q2,q3,[x23,#64]
    fmul v0.4s,v2.4s,v0.4s
    fmul v1.4s,v3.4s,v1.4s
    faddp v0.4s,v0.4s,v0.4s
    faddp s0,v0.2s
    ldr x0,[x21,#48]
    ldr s2,[x0]
    fadd s0,s0,s2
    faddp v1.4s,v1.4s,v1.4s
    faddp s1,v1.2s
    fadd s0,s1,s0
    str s0,[x20,x24,lsl #2]
    add x24,x24,#1
    cmp x24,#32
    b.ne Lpath1Frame
    ldp x27,x28,[sp,#80]
    ldp x25,x26,[sp,#64]
    ldp x23,x24,[sp,#48]
    ldp x21,x22,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp x29,x30,[sp],#112
    ret

// These local helpers clobber x0 and v0..v7,v18..v19; preserve all loop GPRs.
.macro path1Clamp
    fmov v7.4s,#-8.0
    fmax v0.4s,v0.4s,v7.4s
    fmov v7.4s,#8.0
    fmin v0.4s,v0.4s,v7.4s
.endm
.macro path1Rational
    fmul v1.4s,v0.4s,v0.4s
    adrp x0,Lpath1Coefficients@PAGE
    add x0,x0,Lpath1Coefficients@PAGEOFF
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
Lpath1Sigmoid:
    fmov v7.4s,#0.5
    fmul v0.4s,v0.4s,v7.4s
    path1Clamp
    path1Rational
    fmov v7.4s,#0.5
    fmul v0.4s,v0.4s,v7.4s
    fmul v0.4s,v0.4s,v5.4s
    fmul v0.4s,v6.4s,v0.4s
    fmla v7.4s,v4.4s,v0.4s
    mov v0.16b,v7.16b
    ret
Lpath1Candidate:
    path1Clamp
    path1Rational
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
Lpath1Coefficients:
    .long 0x36616fad,0x3b0cc353,0x3df8e2a6,0x3f7fff38
    .long 0x3906fbc3,0x3ca7961c,0x3ee8de5c
