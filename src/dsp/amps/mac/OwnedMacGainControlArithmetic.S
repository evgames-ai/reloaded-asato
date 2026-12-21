// SELF-AUTHORED comparison routines, assembled from this text. No binary
// snippets, original addresses, code mapper or commercial runtime is used.
// The carrier is OWN168B data; only the two20B scalar tuples are accessed.
// Normal libSystem exp10f/fmodf are the explicit mathematical dependencies.
// Return0=unchanged,1=updated; inputs have already passed corpus finite guards.
.text
.p2align 2
.globl _ownedMacGainLinearTarget
_ownedMacGainLinearTarget:
    add x0,x0,#0x80
    b LownedSchedule

.p2align 2
.globl _ownedMacGainDecibels
_ownedMacGainDecibels:
    stp x19,x30,[sp,#-16]!
    mov x19,x0
    mov w8,#0xcccd
    movk w8,#0x3d4c,lsl#16
    fmov s1,w8
    fmul s0,s0,s1
    bl ___exp10f
    add x0,x19,#0x80
    ldp x19,x30,[sp],#16
    b LownedSchedule

.p2align 2
.globl _ownedMacGainPolarity
_ownedMacGainPolarity:
    frinta s0,s0
    fcmp s0,#0.0
    fmov s1,#1.0
    fmov s2,#-1.0
    fcsel s0,s2,s1,gt
    add x0,x0,#0x94
    b LownedSchedule

// Shared OWN20B semantic tuple: Fs,ms,current,target,remaining.
LownedSchedule:
    ldr s1,[x0,#12]
    fabd s1,s1,s0
    mov w8,#0xc5ac
    movk w8,#0x3727,lsl#16
    fmov s2,w8
    fcmp s1,s2
    b.gt LownedChanged
    mov w0,#0
    ret
LownedChanged:
    stp d8,d9,[sp,#-48]!
    stp x19,x30,[sp,#16]
    mov x19,x0
    str s0,[x19,#12]
    ldp s0,s1,[x19]
    mov w8,#0x126f
    movk w8,#0x3a83,lsl#16
    fmov s2,w8
    fmul s0,s0,s2
    fmul s0,s0,s1
    frintm s8,s0
    movi v1.2s,#0x42,lsl#24
    fmov s0,s8
    bl _fmodf
    movi v2.2s,#0x42,lsl#24
    fadd s1,s8,s2
    fmov s2,#16.0
    fcmp s0,s2
    fcsel s1,s8,s1,lt
    fsub s0,s1,s0
    frinta s0,s0
    str s0,[x19,#16]
    ldp x19,x30,[sp,#16]
    ldp d8,d9,[sp],#48
    mov w0,#1
    ret

.p2align 2
.globl _ownedMacGainExp10
_ownedMacGainExp10:
    mov w8,#0xcccd
    movk w8,#0x3d4c,lsl#16
    fmov s1,w8
    fmul s0,s0,s1
    b ___exp10f
