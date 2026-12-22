.set noreorder
.section .entry,"ax"
.globl _start
_start:
    la      $sp, __stack
    li      $t0, 0x8017c000
    li      $gp, 0x8017be3c
    la      $t1, __heap_start
1:
    sw      $zero, 0($t0)
    addiu   $t0, $t0, 4
    bne     $t0, $t1, 1b
    nop
    jal     main
    addiu   $sp, $sp, -16
2:
    b       2b
    nop

/* BIOS A(44h): invalidate the instruction cache after menu DMA. */
.globl psx_flush_cache
psx_flush_cache:
    li      $t0, 0xa0
    jr      $t0
    li      $t1, 0x44
