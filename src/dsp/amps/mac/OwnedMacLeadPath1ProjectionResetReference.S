// Independently authored OWN mathematical reset reference, target-major.
// x0=8-pointer OWN table: matrices Scale/Offset, biases Scale/Offset,
// targets Scale/Offset, currents Scale/Offset. No Source ABI/runtime.
.text
.p2align 2
.globl _ownedMacLeadPath1ProjectionResetReference
_ownedMacLeadPath1ProjectionResetReference:
    mov x17,x0
    ldp x0,x1,[x17,#16]
    ldp x2,x3,[x17,#32]
    mov x4,#0
LleadResetBias:
    ldr q0,[x0,x4]
    ldr q1,[x1,x4]
    str q0,[x2,x4]
    str q1,[x3,x4]
    add x4,x4,#16
    cmp x4,#576
    b.ne LleadResetBias
    ldp x0,x1,[x17,#48]
    movi v0.2d,#0
    mov x4,#0
LleadResetCurrent:
    str q0,[x0,x4]
    str q0,[x1,x4]
    add x4,x4,#16
    cmp x4,#576
    b.ne LleadResetCurrent
    ldp x0,x1,[x17]
    fmov v0.4s,#0.5
    mov x4,#0 // matrix chunk base in bytes
    mov x5,#0 // target chunk base in bytes
LleadResetChunk:
    mov x6,#0 // group of four targets
LleadResetTarget:
    add x7,x5,x6
    ldr q1,[x2,x7]
    ldr q2,[x3,x7]
    add x8,x4,x6
    mov x9,#0
LleadResetFeature:
    ldr q3,[x0,x8]
    ldr q4,[x1,x8]
    fmla v1.4s,v0.4s,v3.4s
    fmla v2.4s,v0.4s,v4.4s
    add x8,x8,#192
    add x9,x9,#1
    cmp x9,#32
    b.ne LleadResetFeature
    str q1,[x2,x7]
    str q2,[x3,x7]
    add x6,x6,#16
    cmp x6,#192
    b.ne LleadResetTarget
    add x4,x4,#1,lsl #12
    add x4,x4,#2048
    add x5,x5,#192
    cmp x5,#576
    b.ne LleadResetChunk
    ret
