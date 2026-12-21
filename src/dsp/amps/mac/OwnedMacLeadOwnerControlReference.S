// Authored OWN references; no shipped code, addresses or object ABI. Only
// own test callbacks and their separately qualified normal system math run.
.text
.p2align 2
.globl _ownedMacLeadTaperReference
_ownedMacLeadTaperReference:
    mov w8,#2
Llead_taper_search:
    ldr s1,[x0,#8]
    fcmp s1,s0
    b.ge Llead_taper_segment
    add x0,x0,#8
    subs w8,w8,#1
    b.ne Llead_taper_search
    ldr s0,[x0,#4]
    ret
Llead_taper_segment:
    ldp s2,s3,[x0]
    ldr s4,[x0,#12]
    fsub s1,s1,s2
    fsub s4,s4,s3
    fsub s0,s0,s2
    fmul s0,s4,s0
    fdiv s0,s0,s1
    fadd s0,s0,s3
    ret

// x0=OWN52B selector,s0=incoming finite float. Gain callback arguments are
// (OWN52B*,unsigned path,float target); it uses an OWN168B math carrier.
// Struct fields: timing16,Gain12x2,requested40,current44,pending48,opaque3.
.p2align 2
.globl _ownedMacLeadSelectorReference
_ownedMacLeadSelectorReference:
    stp x29,x30,[sp,#-48]!
    mov x29,sp
    stp x19,x20,[sp,#16]
    stp x21,x22,[sp,#32]
    mov x19,x0
    fcvtas w22,s0
    ldrb w8,[x19,#48]
    cbz w8,Llead_selector_new
    ldr w9,[x19,#44]
    cbz w9,Llead_selector_old_zero
    cmp w9,#1
    b.ne Llead_selector_old_clear
    ldr w10,[x19,#40]
    cbnz w10,Llead_selector_old_clear
    str wzr,[x19,#44]
    mov w1,#0
    b Llead_selector_reactivate
Llead_selector_old_zero:
    ldr w10,[x19,#40]
    cmp w10,#1
    b.ne Llead_selector_old_clear
    mov w8,#1
    str w8,[x19,#44]
    mov w1,#1
Llead_selector_reactivate:
    mov x0,x19
    fmov s0,#1.0
    bl _ownedMacLeadSelectorGainReference
Llead_selector_old_clear:
    strb wzr,[x19,#48]
Llead_selector_new:
    cmp w22,#0
    cset w20,gt
    ldr w9,[x19,#40]
    cmp w9,w20
    b.eq Llead_selector_exit
    str w20,[x19,#40]
    ldr w9,[x19,#44]
    cbz w20,Llead_selector_request_zero
    cbnz w9,Llead_selector_pending
    mov w1,#0
    b Llead_selector_deactivate
Llead_selector_request_zero:
    cmp w9,#1
    b.ne Llead_selector_pending
    mov w1,#1
Llead_selector_deactivate:
    mov x0,x19
    fmov s0,wzr
    bl _ownedMacLeadSelectorGainReference
Llead_selector_pending:
    mov w8,#1
    strb w8,[x19,#48]
Llead_selector_exit:
    ldp x21,x22,[sp,#32]
    ldp x19,x20,[sp,#16]
    ldp x29,x30,[sp],#48
    ret
