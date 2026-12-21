// Independently authored OWN mathematical test reference, not shipped code.
// Numeric inputs/model pointers only. No Source image, symbols, ABI objects,
// runtime, offsets, file loading, protected code or fallback. Test target only.
// x0=Raw4, x1=pointer table (ten entries, declared by the test).
.text
.p2align 2
.globl _ownedMacLeadPath1BackMathReference
_ownedMacLeadPath1BackMathReference:
    stp x29,x30,[sp,#-96]!
    mov x29,sp
    stp x19,x20,[sp,#16]
    stp x21,x22,[sp,#32]
    stp x23,x24,[sp,#48]
    stp x25,x26,[sp,#64]
    stp x27,x28,[sp,#80]
    mov x19,x0
    mov x20,x1
    ldp x21,x22,[x20] // weights, biases, both advanced across all3 layers.
    ldr x23,[x20,#16] // scratch64
    mov x24,#0 // layer
    mov x25,#4 // inputs for first layer
LleadBackConditionLayer:
    mov x26,#0 // output row
LleadBackConditionRow:
    ldr s0,[x22],#4
    mov x27,#0
LleadBackConditionInput:
    ldr s1,[x19,x27,lsl #2]
    ldr s2,[x21],#4
    fmadd s0,s1,s2,s0
    add x27,x27,#1
    cmp x27,x25
    b.ne LleadBackConditionInput
    add x28,x23,#128
    str s0,[x28,x26,lsl #2]
    add x26,x26,#1
    cmp x26,#32
    b.ne LleadBackConditionRow
    mov x26,#0
LleadBackConditionActivation:
    add x28,x23,#128
    ldr s0,[x28,x26,lsl #2]
    bl _tanhf
    str s0,[x23,x26,lsl #2]
    add x26,x26,#1
    cmp x26,#32
    b.ne LleadBackConditionActivation
    add x24,x24,#1
    mov x19,x23
    mov x25,#32
    cmp x24,#3
    b.ne LleadBackConditionLayer
    ldr x24,[x20,#24] // publish32 features
    mov x25,#0
LleadBackConditionFeatures:
    ldr q0,[x23,x25]
    str q0,[x24,x25]
    add x25,x25,#16
    cmp x25,#128
    b.ne LleadBackConditionFeatures
    ldp x0,x1,[x20,#48] // scale/offset biases
    ldp x2,x3,[x20,#64] // scale/offset targets
    mov x4,#0
LleadBackConditionBiases:
    ldr q0,[x0,x4]
    ldr q1,[x1,x4]
    str q0,[x2,x4]
    str q1,[x3,x4]
    add x4,x4,#16
    cmp x4,#576
    b.ne LleadBackConditionBiases
    ldp x0,x1,[x20,#32] // scale/offset matrices
    mov x4,#0 // target chunk in bytes
LleadBackConditionChunk:
    mov x5,#0 // feature offset in bytes
LleadBackConditionFeature:
    ldr s0,[x24,x5]
    dup v0.4s,v0.s[0]
    mov x6,#0 // target offset within48-target chunk
LleadBackConditionTargets:
    add x7,x4,x6
    ldr q1,[x2,x7]
    ldr q2,[x3,x7]
    ldr q3,[x0,x6]
    ldr q4,[x1,x6]
    fmla v1.4s,v0.4s,v3.4s
    fmla v2.4s,v0.4s,v4.4s
    str q1,[x2,x7]
    str q2,[x3,x7]
    add x6,x6,#16
    cmp x6,#192
    b.ne LleadBackConditionTargets
    add x0,x0,#192
    add x1,x1,#192
    add x5,x5,#4
    cmp x5,#128
    b.ne LleadBackConditionFeature
    add x4,x4,#192
    cmp x4,#576
    b.ne LleadBackConditionChunk
    ldp x27,x28,[sp,#80]
    ldp x25,x26,[sp,#64]
    ldp x23,x24,[sp,#48]
    ldp x21,x22,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp x29,x30,[sp],#96
    ret
