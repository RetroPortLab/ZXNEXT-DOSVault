# NEXTDOSVAULT: a game program's header (service.h) and start
# GAME_TITLE, GAME_DIR, GAME_EXT, GAME_FILES, GAME_FLAGS, GAME_ACTIONS come from the game's
# own header.inc
#include "header.inc"

#define FIELD(text, size) 99: .ascii text ; .zero (size) - (. - 99b)

	.section .header, "ax"
	.option push
	.option norvc
	.option norelax
	j    _start
	.option pop
	.ascii "NGAM"
	.word 1
	.word __image_bytes
	.word GAME_FLAGS
	.word 0, 0, 0
	FIELD(GAME_TITLE, 32)
	FIELD(GAME_DIR, 32)
	FIELD(GAME_EXT, 16)
	.zero 16
#ifndef GAME_ACTIONS
#define GAME_ACTIONS ""
#endif
	FIELD(GAME_FILES, 512)
	FIELD(GAME_ACTIONS, 512)
	.global ng_args
ng_args:
	.zero 896

	.section .text.start, "ax"
	.global _start
_start:
	.option push
	.option norelax
	la   gp, __global_pointer$
	.option pop
	la   sp, __stack_top
	la   t0, trap
	csrw mtvec, t0
#ifdef __riscv_flen
	li   t0, 0x2000                        # the FPU on (mstatus.FS: initial); a core
	csrs mstatus, t0                       # without one (before 0.24) keeps FS at 0, and
	csrr t1, mstatus                       # the game says so (ng_main)
	and  t1, t1, t0
	beqz t1, 1f
	fscsr zero
1:
#endif
	la   t0, __bss_start
	la   t1, __bss_end
1:	bgeu t0, t1, 2f
	sw   zero, 0(t0)
	addi t0, t0, 4
	j    1b
2:	call ng_main

	.align 4
trap:
	addi sp, sp, -64
	sw   ra,  0(sp)
	sw   t0,  4(sp)
	sw   t1,  8(sp)
	sw   t2, 12(sp)
	sw   t3, 16(sp)
	sw   t4, 20(sp)
	sw   t5, 24(sp)
	sw   t6, 28(sp)
	sw   a0, 32(sp)
	sw   a1, 36(sp)
	sw   a2, 40(sp)
	sw   a3, 44(sp)
	sw   a4, 48(sp)
	sw   a5, 52(sp)
	sw   a6, 56(sp)
	sw   a7, 60(sp)
	csrr a0, mcause
	csrr a1, mepc
	csrr a2, mtval
	call ng_trap
	lw   ra,  0(sp)
	lw   t0,  4(sp)
	lw   t1,  8(sp)
	lw   t2, 12(sp)
	lw   t3, 16(sp)
	lw   t4, 20(sp)
	lw   t5, 24(sp)
	lw   t6, 28(sp)
	lw   a0, 32(sp)
	lw   a1, 36(sp)
	lw   a2, 40(sp)
	lw   a3, 44(sp)
	lw   a4, 48(sp)
	lw   a5, 52(sp)
	lw   a6, 56(sp)
	lw   a7, 60(sp)
	addi sp, sp, 64
	mret
