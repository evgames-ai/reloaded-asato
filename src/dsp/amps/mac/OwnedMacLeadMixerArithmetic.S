// Authored OWN arithmetic; no shipped opcodes, pointers or Source calls.
// Caller supplies validated exclusive semantic storage.
.text
.p2align 2
.globl _ownedMacLeadRingReference
_ownedMacLeadRingReference:
    ldr w8,[x1,#512]
    ldr w9,[x1,#516]
    mov x10,#0
Llead_ring_sample:
    ldr w11,[x0,x10,lsl #2]
    str w11,[x1,x8,lsl #2]
    sub w12,w8,w9
    and w12,w12,#127
    ldr w11,[x1,x12,lsl #2]
    str w11,[x0,x10,lsl #2]
    add w8,w8,#1
    and w8,w8,#127
    add x10,x10,#1
    cmp x10,#32
    b.ne Llead_ring_sample
    str w8,[x1,#512]
    ret

// x0=path0,x1=path1,x2=output32. One FADD, path1+path0; no +0 seed.
.p2align 2
.globl _ownedMacLeadPairMixReference
_ownedMacLeadPairMixReference:
    mov x8,#0
Llead_pair_mix:
    ldr s0,[x1,x8,lsl #2]
    ldr s1,[x0,x8,lsl #2]
    fadd s0,s0,s1
    str s0,[x2,x8,lsl #2]
    add x8,x8,#1
    cmp x8,#32
    b.ne Llead_pair_mix
    ret

// x0=OWN52B selector, with fades already processed for this block. Shared
// test gain callback calls independent OwnGainA64 on its own168B carrier.
// current/requested may be any signed32; only explicit0<->1 tails schedule.
.p2align 2
.globl _ownedMacLeadHandoffReference
_ownedMacLeadHandoffReference:
    stp x19,x30,[sp,#-16]!
    mov x19,x0
    ldr w8,[x19,#44]
    cbz w8,Llead_tail_current_zero
    cmp w8,#1
    b.ne Llead_tail_exit
    ldr w9,[x19,#40]
    cbnz w9,Llead_tail_exit
    ldr s0,[x19,#32]
    ldr s1,[x19,#28]
    fabd s0,s0,s1
    mov w10,#0xc5ac
    movk w10,#0x3727,lsl #16
    fmov s1,w10
    fcmp s0,s1
    b.le Llead_tail_commit_zero
    ldr s0,[x19,#36]
    fcmp s0,#0.0
    b.gt Llead_tail_exit
Llead_tail_commit_zero:
    str wzr,[x19,#44]
    mov w1,#0
    b Llead_tail_schedule
Llead_tail_current_zero:
    ldr w9,[x19,#40]
    cmp w9,#1
    b.ne Llead_tail_exit
    ldr s0,[x19,#20]
    ldr s1,[x19,#16]
    fabd s0,s0,s1
    mov w10,#0xc5ac
    movk w10,#0x3727,lsl #16
    fmov s1,w10
    fcmp s0,s1
    b.le Llead_tail_commit_one
    ldr s0,[x19,#24]
    fcmp s0,#0.0
    b.gt Llead_tail_exit
Llead_tail_commit_one:
    mov w8,#1
    str w8,[x19,#44]
    mov w1,#1
Llead_tail_schedule:
    strb wzr,[x19,#48]
    mov x0,x19
    fmov s0,#1.0
    bl _ownedMacLeadSelectorGainReference
Llead_tail_exit:
    ldp x19,x30,[sp],#16
    ret
