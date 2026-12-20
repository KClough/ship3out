.set noreorder
.section .entry,"ax"
.globl _start
_start:
#ifndef SHIP_PSX_2MB
    /* Do not clear the program through a retail 2 MiB RAM mirror. */
    li      $t0, 0x80010000
    lw      $t1, 0($t0)
    li      $t2, 0x80210000
    sw      $zero, 0($t2)
    lw      $t3, 0($t0)
    nop
    bne     $t1, $t3, 2f
    sw      $t1, 0($t0)
#endif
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
