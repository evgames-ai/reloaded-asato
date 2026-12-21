// Authored OWN numeric references; never extracted Source instructions.
// Direct gain presnap bypasses timing/scheduler: x0=tuple20{Fs,ms,current,target,count},
// s0=desired linear, s1=new Fs. Preserve old target <=epsilon, including -0.
.text
.p2align 2
.globl _ownedMacLeadPrepareGainReference
_ownedMacLeadPrepareGainReference:
    str s1,[x0]
    ldr s1,[x0,#12]
    fabd s2,s1,s0
    mov w8,#0xc5ac
    movk w8,#0x3727,lsl#16
    fmov s3,w8
    fcmp s2,s3
    b.le Llead_prepare_retained
    fmov s1,s0
    str s1,[x0,#12]
Llead_prepare_retained:
    str s1,[x0,#8]
    str wzr,[x0,#16]
    ret

// Separate source-semantic dB scaling/tailcall into system __exp10f.
.p2align 2
.globl _ownedMacLeadPrepareDecibelsReference
_ownedMacLeadPrepareDecibelsReference:
    mov w8,#0xcccd
    movk w8,#0x3d4c,lsl#16
    fmov s1,w8
    fmul s0,s0,s1
    b ___exp10f

.p2align 2
.globl _ownedMacLeadPreparePolarityReference
_ownedMacLeadPreparePolarityReference:
    frinta s0,s0
    fcmp s0,#0.0
    fmov s0,#1.0
    fmov s1,#-1.0
    fcsel s0,s1,s0,gt
    ret
