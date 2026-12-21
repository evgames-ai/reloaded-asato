// Self-authored A64 arithmetic transcription, not copied vendor instructions.
// Inputs: x0=history,x1=coefficients,w2=taps,w3=degree,w4=distance,s0=invOut.
// Returns s0. Only caller-saved registers are touched. Test-only code.
.text
.p2align 2
.globl _ownedMacResamplingOutput
_ownedMacResamplingOutput:
    ucvtf s1, w4
    fmov s2, #-0.5
    fmadd s1, s0, s1, s2
    movi d0, #0
    mov w8, #0
    add w9, w3, #1
L_owned_resampling_tap:
    madd w10, w9, w8, w3
    ldr s2, [x1, w10, uxtw #2]
    subs w11, w3, #1
    b.mi L_owned_resampling_dot
L_owned_resampling_power:
    madd w10, w9, w8, w11
    ldr s3, [x1, w10, uxtw #2]
    fmadd s2, s2, s1, s3
    subs w11, w11, #1
    b.pl L_owned_resampling_power
L_owned_resampling_dot:
    ldr s3, [x0, w8, uxtw #2]
    fmadd s0, s3, s2, s0
    add w8, w8, #1
    cmp w8, w2
    b.lo L_owned_resampling_tap
    ret
