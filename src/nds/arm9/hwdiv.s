@ Quotient in r0:r1 and remainder in r2:r3, as the run-time ABI returns them.
    .section .itcm.text.hwdiv, "ax", %progbits
    .arm
    .align 2
    .global __wrap___aeabi_uldivmod
    .type __wrap___aeabi_uldivmod, %function
__wrap___aeabi_uldivmod:
    push    {r4, lr}
    sub     sp, sp, #24
    add     r4, sp, #8
    str     r4, [sp]
    bl      ds_uldivmod
    add     r4, sp, #8
    ldmia   r4, {r0-r3}
    add     sp, sp, #24
    pop     {r4, pc}

    .global __wrap___aeabi_ldivmod
    .type __wrap___aeabi_ldivmod, %function
__wrap___aeabi_ldivmod:
    push    {r4, lr}
    sub     sp, sp, #24
    add     r4, sp, #8
    str     r4, [sp]
    bl      ds_ldivmod
    add     r4, sp, #8
    ldmia   r4, {r0-r3}
    add     sp, sp, #24
    pop     {r4, pc}

