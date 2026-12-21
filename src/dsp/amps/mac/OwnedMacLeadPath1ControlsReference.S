// Independently authored OWN loops, no shipped instructions/addresses or
// commercial code calls. Only ordinary system math is used. Caller owns data.
.text
.p2align 2
.globl _ownedMacLeadPath1ControlCurveReference
_ownedMacLeadPath1ControlCurveReference:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    mov w9, #10
Lcontrol_search:
    ldr s1, [x0, #8]
    fcmp s1, s0
    b.ge Lcontrol_segment
    add x0, x0, #8
    subs w9, w9, #1
    b.ne Lcontrol_search
    ldr s0, [x0, #4]
    b Lcontrol_exp
Lcontrol_segment:
    ldp s2, s3, [x0]
    ldr s4, [x0, #12]
    fsub s1, s1, s2
    fsub s4, s4, s3
    fsub s0, s0, s2
    fmul s0, s4, s0
    fdiv s0, s0, s1
    fadd s0, s0, s3
Lcontrol_exp:
    mov w10, #0xcccd
    movk w10, #0x3d4c, lsl #16
    fmov s1, w10
    fmul s0, s0, s1
    bl ___exp10f
    ldp x29, x30, [sp], #16
    ret

// x0 raw8,x1 embedding128,x2 own160B frame. The test calls only after its own
// domain validation. The conversion/reduction and both copies are separate
// from the C++ implementation. No callback, MLP or commercial object access.
.p2align 2
.globl _ownedMacLeadPath1InputFrameReference
_ownedMacLeadPath1InputFrameReference:
    ldr s0, [x0, #20]
    fcvtzu w9, s0
    ldr s0, [x0, #24]
    fcvtzu w10, s0
    ldr s0, [x0, #28]
    fcvtzu w11, s0
    stp w9, w10, [x2]
    str w11, [x2, #8]
    add w10, w10, w11, lsl #1
    add w9, w9, w10, lsl #1
    add x1, x1, x9, lsl #6
    add x3, x2, #12
    mov w9, #16
Lcontrol_embedding:
    ldr w10, [x1], #4
    str w10, [x3], #4
    subs w9, w9, #1
    b.ne Lcontrol_embedding
    add x3, x2, #76
    mov w9, #5
Lcontrol_raw:
    ldr w10, [x0], #4
    str w10, [x3], #4
    subs w9, w9, #1
    b.ne Lcontrol_raw
    add x1, x2, #12
    mov w9, #16
Lcontrol_vector_embedding:
    ldr w10, [x1], #4
    str w10, [x3], #4
    subs w9, w9, #1
    b.ne Lcontrol_vector_embedding
    ret
