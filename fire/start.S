.section .text.start,"ax"
.globl _start
_start:
    msr daifset, #0xf
    adr x1, stack_top
    mov sp, x1
    adr x2, vectors
    mrs x3, CurrentEL
    cmp x3, #8
    b.eq 2f
    msr vbar_el1, x2
    b 3f
2:  msr vbar_el2, x2
3:  isb
    adrp x1, _start
    sub x1, x1, #0x10, lsl #12
    bl cmain
1:  wfi
    b 1b
.globl enter_el1
enter_el1:
    msr elr_el2, x0
    mov x0, x1
    mov x2, #0x3c5
    msr spsr_el2, x2
    mov x1, xzr
    mov x2, xzr
    mov x3, xzr
    eret
.globl drop_plain
drop_plain:
    mov x2, x0
    mov x0, x1
    br x2
.balign 2048
vectors:
.rept 16
    b common
    .balign 128
.endr
common:
    sub sp, sp, #192
    stp x0,x1,[sp]
    stp x2,x3,[sp,#16]
    stp x4,x5,[sp,#32]
    stp x6,x7,[sp,#48]
    stp x8,x9,[sp,#64]
    stp x10,x11,[sp,#80]
    stp x12,x13,[sp,#96]
    stp x14,x15,[sp,#112]
    stp x16,x17,[sp,#128]
    stp x18,x30,[sp,#144]
    bl on_exception
    ldp x0,x1,[sp]
    ldp x2,x3,[sp,#16]
    ldp x4,x5,[sp,#32]
    ldp x6,x7,[sp,#48]
    ldp x8,x9,[sp,#64]
    ldp x10,x11,[sp,#80]
    ldp x12,x13,[sp,#96]
    ldp x14,x15,[sp,#112]
    ldp x16,x17,[sp,#128]
    ldp x18,x30,[sp,#144]
    add sp, sp, #192
.globl the_eret
the_eret: eret
.macro SAVE kind
    sub sp, sp, #256
    stp x0,x1,[sp]
    stp x2,x3,[sp,#16]
    stp x4,x5,[sp,#32]
    stp x6,x7,[sp,#48]
    stp x8,x9,[sp,#64]
    stp x10,x11,[sp,#80]
    stp x12,x13,[sp,#96]
    stp x14,x15,[sp,#112]
    stp x16,x17,[sp,#128]
    stp x18,x19,[sp,#144]
    stp x20,x21,[sp,#160]
    stp x22,x23,[sp,#176]
    stp x24,x25,[sp,#192]
    stp x26,x27,[sp,#208]
    stp x28,x29,[sp,#224]
    str x30,[sp,#240]
    mov x0, sp
    mov x1, #\kind
    b hyp_common
.endm
.balign 2048
.globl hyp_vectors
hyp_vectors:
.rept 4
    SAVE 0
    .balign 128
    SAVE 1
    .balign 128
    SAVE 1
    .balign 128
    SAVE 1
    .balign 128
.endr
hyp_common:
    bl hyp_trap
    ldp x2,x3,[sp,#16]
    ldp x4,x5,[sp,#32]
    ldp x6,x7,[sp,#48]
    ldp x8,x9,[sp,#64]
    ldp x10,x11,[sp,#80]
    ldp x12,x13,[sp,#96]
    ldp x14,x15,[sp,#112]
    ldp x16,x17,[sp,#128]
    ldp x18,x19,[sp,#144]
    ldp x20,x21,[sp,#160]
    ldp x22,x23,[sp,#176]
    ldp x24,x25,[sp,#192]
    ldp x26,x27,[sp,#208]
    ldp x28,x29,[sp,#224]
    ldr x30,[sp,#240]
    ldp x0,x1,[sp]
    add sp, sp, #256
    eret
.balign 16
.space 16384
stack_top:
