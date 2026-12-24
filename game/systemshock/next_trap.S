# NEXTDOSVAULT: System Shock's own trap entry.  The engine keeps the game's
# data as the PC program did, with words at any address, and here and there
# reads one through a plain pointer.  The game CPU stops at a word that isn't
# on a 4-byte line: such a read or write is done here a byte at a time
# (next_align.c), and the program goes on.  All else goes to the library's
# ng_trap, as from its own entry (game/lib/crt0.S).
# GPL-3.0 or later
	.text
	.align 4
	.global next_trap
next_trap:
	addi sp, sp, -144
	sw   x1,  4(sp)
	sw   x3, 12(sp)
	sw   x4, 16(sp)
	sw   x5, 20(sp)
	sw   x6, 24(sp)
	sw   x7, 28(sp)
	sw   x8, 32(sp)
	sw   x9, 36(sp)
	sw   x10, 40(sp)
	sw   x11, 44(sp)
	sw   x12, 48(sp)
	sw   x13, 52(sp)
	sw   x14, 56(sp)
	sw   x15, 60(sp)
	sw   x16, 64(sp)
	sw   x17, 68(sp)
	sw   x18, 72(sp)
	sw   x19, 76(sp)
	sw   x20, 80(sp)
	sw   x21, 84(sp)
	sw   x22, 88(sp)
	sw   x23, 92(sp)
	sw   x24, 96(sp)
	sw   x25, 100(sp)
	sw   x26, 104(sp)
	sw   x27, 108(sp)
	sw   x28, 112(sp)
	sw   x29, 116(sp)
	sw   x30, 120(sp)
	sw   x31, 124(sp)
	sw   zero, 0(sp)
	addi t0, sp, 144
	sw   t0,  8(sp)                 # (the stack pointer as it was)
	csrr s0, mepc
	sw   s0, 128(sp)
	csrr a0, mcause
	li   t0, 4
	beq  a0, t0, 1f
	li   t0, 6
	bne  a0, t0, 2f
1:	mv   a0, sp
	mv   a1, s0
	call next_misaligned
	beqz a0, 3f
	addi s0, s0, 4                  # done: on to the next instruction
	j    4f
3:	csrr a0, mcause
2:	mv   a1, s0
	csrr a2, mtval
	call ng_trap
4:	csrw mepc, s0
	lw   x1,  4(sp)
	lw   x3, 12(sp)
	lw   x4, 16(sp)
	lw   x5, 20(sp)
	lw   x6, 24(sp)
	lw   x7, 28(sp)
	lw   x8, 32(sp)
	lw   x9, 36(sp)
	lw   x10, 40(sp)
	lw   x11, 44(sp)
	lw   x12, 48(sp)
	lw   x13, 52(sp)
	lw   x14, 56(sp)
	lw   x15, 60(sp)
	lw   x16, 64(sp)
	lw   x17, 68(sp)
	lw   x18, 72(sp)
	lw   x19, 76(sp)
	lw   x20, 80(sp)
	lw   x21, 84(sp)
	lw   x22, 88(sp)
	lw   x23, 92(sp)
	lw   x24, 96(sp)
	lw   x25, 100(sp)
	lw   x26, 104(sp)
	lw   x27, 108(sp)
	lw   x28, 112(sp)
	lw   x29, 116(sp)
	lw   x30, 120(sp)
	lw   x31, 124(sp)
	lw   sp,  8(sp)
	mret
