/* SPDX-License-Identifier: MIT
 * MIPS little-endian o32 executable entry. Use the appliance's uClibc,
 * without the build host's glibc crt objects. No C constructors.
 */
    .abicalls
    .text
    .align 2
    .globl __start
    .type __start,@function
    .set noreorder
__start:
    bal     1f
    move    $fp,$zero
1:  .cpload $ra
    move    $ra,$zero
    move    $t0,$sp
    lw      $a1,0($t0)
    addiu   $a2,$t0,4
    li      $t1,-16
    and     $sp,$sp,$t1
    addiu   $sp,$sp,-32
    sw      $zero,16($sp)
    sw      $v0,20($sp)
    sw      $t0,24($sp)
    la      $a0,main
    lw      $t9,%call16(__uClibc_main)($gp)
    jalr    $t9
    move    $a3,$zero
    break   0
    .size __start,.-__start
    .section .note.GNU-stack,"",@progbits
