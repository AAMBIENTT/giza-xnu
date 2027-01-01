.globl _start
_start:
    mrs x1, mpidr_el1
    and x1, x1, #3
    cbnz x1, park
    mrs x1, CurrentEL
    cmp x1, #8
    b.ne el1
    mov x1, #0x80000000        // EL1 is 64-bit
    msr hcr_el2, x1
    mov x1, #3
    msr cnthctl_el2, x1
    msr cntvoff_el2, xzr
    mov x1, #0x33ff
    msr cptr_el2, x1
    msr vpidr_el2, xzr
    mrs x1, midr_el1
    msr vpidr_el2, x1
    mrs x1, mpidr_el1
    msr vmpidr_el2, x1
    ldr x1, =0x30d00800
    msr sctlr_el1, x1
    mov x1, #0x3c5
    msr spsr_el2, x1
    adr x1, el1
    msr elr_el2, x1
    eret
el1:
    ic iallu
    dsb sy
    isb
    ldr x0, =BOOTARGS
    ldr x1, =ENTRY
    br x1
park: wfe
    b park
