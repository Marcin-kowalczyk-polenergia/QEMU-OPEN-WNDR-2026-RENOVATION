/* Fallback startup for the little-endian MIPS o32 2014 uClibc loader.
 * Uses the verified argument convention of the original /usr/sbin/nvram.
 * The helper has no own init/fini callbacks. Not used with the static build. */
.set noreorder
.set nomips16
.text
.globl _start
.ent _start
_start:
    move $ra,$zero
    bal 1f
    nop
1:
    .cpload $ra
    move $ra,$zero
    lw $a0,%got(main)($gp)
    lw $a1,0($sp)
    addiu $a2,$sp,4
    li $t0,-8
    and $sp,$sp,$t0
    addiu $sp,$sp,-32
    move $a3,$zero
    sw $zero,16($sp)
    sw $v0,20($sp)
    sw $sp,24($sp)
    lw $t9,%call16(__uClibc_main)($gp)
    jalr $t9
    nop
2:  b 2b
    nop
.end _start
