// OWN mathematical reference with an independently ordered scalar projector.
// No Source code, addresses, objects or runtime. Only normal system tanhf.
// x0=raw21/4,x1=10entry pointer table,w2=inputCount,w3=projectionLayers2/1.
.text
.p2align 2
.globl _ownedMacLeadPath0ConditionerReference
_ownedMacLeadPath0ConditionerReference:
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
    ldp x21,x22,[x20] // weights,bias
    ldr x23,[x20,#16] // scratch64
    mov w24,#0
    mov w25,w2
Lpath0_mlp_layer:
    mov x26,#0
Lpath0_mlp_row:
    ldr s0,[x22],#4
    mov x27,#0
Lpath0_mlp_input:
    ldr s1,[x19,x27,lsl #2]
    ldr s2,[x21],#4
    fmadd s0,s1,s2,s0
    add x27,x27,#1
    cmp x27,x25
    b.ne Lpath0_mlp_input
    add x28,x23,#128
    str s0,[x28,x26,lsl #2]
    add x26,x26,#1
    cmp x26,#32
    b.ne Lpath0_mlp_row
    mov x26,#0
Lpath0_mlp_activation:
    add x28,x23,#128
    ldr s0,[x28,x26,lsl #2]
    bl _tanhf
    str s0,[x23,x26,lsl #2]
    add x26,x26,#1
    cmp x26,#32
    b.ne Lpath0_mlp_activation
    add w24,w24,#1
    mov x19,x23
    mov w25,#32
    cmp w24,#3
    b.ne Lpath0_mlp_layer
    ldr x24,[x20,#24] // publish features
    mov x25,#0
Lpath0_features:
    ldr q0,[x23,x25]
    str q0,[x24,x25]
    add x25,x25,#16
    cmp x25,#128
    b.ne Lpath0_features
    ldp x0,x1,[x20,#32] // scale/offset matrices, advanced one layer at a time
    ldp x2,x3,[x20,#48] // scale/offset bias
    ldp x4,x5,[x20,#64] // scale/offset targets
    ldr w6,[sp,#96]
Lpath0_projection_layer:
    mov x7,#0
Lpath0_projection_target:
    ldr s0,[x2,x7]
    ldr s1,[x3,x7]
    add x8,x0,x7
    add x9,x1,x7
    mov x10,#0
Lpath0_projection_feature:
    ldr s2,[x24,x10]
    ldr s3,[x8]
    ldr s4,[x9]
    fmadd s0,s2,s3,s0
    fmadd s1,s2,s4,s1
    add x8,x8,#384
    add x9,x9,#384
    add x10,x10,#4
    cmp x10,#128
    b.ne Lpath0_projection_feature
    str s0,[x4,x7]
    str s1,[x5,x7]
    add x7,x7,#4
    cmp x7,#384
    b.ne Lpath0_projection_target
    add x0,x0,#3,lsl #12
    add x1,x1,#3,lsl #12
    add x2,x2,#384
    add x3,x3,#384
    add x4,x4,#384
    add x5,x5,#384
    subs w6,w6,#1
    b.ne Lpath0_projection_layer
    ldp x27,x28,[sp,#80]
    ldp x25,x26,[sp,#64]
    ldp x23,x24,[sp,#48]
    ldp x21,x22,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp x29,x30,[sp],#112
    ret

// Independent scalar numeric reset, x0=8ptr table,w1=layers2/1. No MLP or
// hidden/scratch/features access; current prefixes become positive zero.
.p2align 2
.globl _ownedMacLeadPath0ProjectionResetReference
_ownedMacLeadPath0ProjectionResetReference:
    mov w17,w1
    ldp x2,x3,[x0] // matrices
    ldp x4,x5,[x0,#16] // biases
    ldp x6,x7,[x0,#32] // targets
    ldp x8,x9,[x0,#48] // currents
    mov w11,#384
    mul w11,w17,w11
    mov x10,#0
Lpath0_reset_copy:
    ldr w12,[x4,x10]
    ldr w13,[x5,x10]
    str w12,[x6,x10]
    str w13,[x7,x10]
    str wzr,[x8,x10]
    str wzr,[x9,x10]
    add x10,x10,#4
    cmp x10,x11
    b.ne Lpath0_reset_copy
    fmov s2,#0.5
Lpath0_reset_layer:
    mov x10,#0
Lpath0_reset_target:
    ldr s0,[x6,x10]
    ldr s1,[x7,x10]
    add x11,x2,x10
    add x12,x3,x10
    mov w13,#32
Lpath0_reset_feature:
    ldr s3,[x11]
    ldr s4,[x12]
    fmadd s0,s2,s3,s0
    fmadd s1,s2,s4,s1
    add x11,x11,#384
    add x12,x12,#384
    subs w13,w13,#1
    b.ne Lpath0_reset_feature
    str s0,[x6,x10]
    str s1,[x7,x10]
    add x10,x10,#4
    cmp x10,#384
    b.ne Lpath0_reset_target
    add x2,x2,#3,lsl #12
    add x3,x3,#3,lsl #12
    add x6,x6,#384
    add x7,x7,#384
    subs w17,w17,#1
    b.ne Lpath0_reset_layer
    ret
