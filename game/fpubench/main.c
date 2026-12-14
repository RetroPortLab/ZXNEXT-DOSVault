// NEXTDOSVAULT: for the simulations only.  The FPU's and the pipeline's
// times: chains of dependent operations (latency) and independent ones
// (throughput), on the real CPU (sim/tb_game.v) and in sim/ngemu.c.
// GPL-2.0 or later
#include <stdio.h>
#include <stdint.h>
#include "ngame.h"

static volatile uint32_t sink;
#define N 2000
#define T(name, body) do { uint32_t c0 = NG_US; __asm__ volatile("" ::: "memory"); body; __asm__ volatile("" ::: "memory"); uint32_t t = NG_US - c0; \
	printf("%-10s %5u us\n", name, (unsigned)t); fflush(stdout); } while (0)
#define LOOP(asmtext, ...) __asm__ volatile("li t0, %[n]\n1:\n" asmtext "\naddi t0, t0, -1\nbnez t0, 1b" : : [n]"i"(N), ##__VA_ARGS__ : "t0", "t1", "t2", "ft0", "ft1", "ft2", "ft3", "ft4", "ft5", "ft6", "ft7", "memory")
static float mem[8] __attribute__((aligned(32))) = { 1, 2, 3, 4, 5, 6, 7, 8 };

int main(int argc, char **argv)
{
	__asm__ volatile("fmv.w.x ft0, zero\nfmv.w.x ft1, zero\nfmv.w.x ft2, zero\nfmv.w.x ft3, zero\nfmv.w.x ft4, zero\nfmv.w.x ft5, zero\nfmv.w.x ft6, zero\nfmv.w.x ft7, zero" ::: "ft0","ft1","ft2","ft3","ft4","ft5","ft6","ft7");
	T("empty",   LOOP(""));
	T("nop8",    LOOP("nop\nnop\nnop\nnop\nnop\nnop\nnop\nnop"));
	T("addchain",LOOP("add t1,t1,t0\nadd t1,t1,t0\nadd t1,t1,t0\nadd t1,t1,t0"));
	T("mulchain",LOOP("mul t1,t1,t0\nmul t1,t1,t0\nmul t1,t1,t0\nmul t1,t1,t0"));
	T("lduse",   LOOP("lw t1,0(%[p])\nadd t2,t1,t1\nlw t1,4(%[p])\nadd t2,t1,t1", [p]"r"(mem)));
	T("ldnouse", LOOP("lw t1,0(%[p])\nnop\nnop\nadd t2,t1,t1\nlw t1,4(%[p])\nnop\nnop\nadd t2,t1,t1", [p]"r"(mem)));
	T("fadddep", LOOP("fadd.s ft0,ft0,ft1\nfadd.s ft0,ft0,ft1\nfadd.s ft0,ft0,ft1\nfadd.s ft0,ft0,ft1"));
	T("faddind", LOOP("fadd.s ft0,ft4,ft5\nfadd.s ft1,ft4,ft5\nfadd.s ft2,ft4,ft5\nfadd.s ft3,ft4,ft5"));
	T("fmuldep", LOOP("fmul.s ft0,ft0,ft1\nfmul.s ft0,ft0,ft1\nfmul.s ft0,ft0,ft1\nfmul.s ft0,ft0,ft1"));
	T("fmulind", LOOP("fmul.s ft0,ft4,ft5\nfmul.s ft1,ft4,ft5\nfmul.s ft2,ft4,ft5\nfmul.s ft3,ft4,ft5"));
	T("fmadep",  LOOP("fmadd.s ft0,ft0,ft1,ft2\nfmadd.s ft0,ft0,ft1,ft2\nfmadd.s ft0,ft0,ft1,ft2\nfmadd.s ft0,ft0,ft1,ft2"));
	T("fmaind",  LOOP("fmadd.s ft0,ft4,ft5,ft6\nfmadd.s ft1,ft4,ft5,ft6\nfmadd.s ft2,ft4,ft5,ft6\nfmadd.s ft3,ft4,ft5,ft6"));
	T("fdivdep", LOOP("fdiv.s ft0,ft0,ft1\nfdiv.s ft0,ft0,ft1"));
	T("fdivind", LOOP("fdiv.s ft0,ft4,ft5\nfdiv.s ft1,ft4,ft5"));
	T("fsqrt",   LOOP("fsqrt.s ft0,ft4\nfsqrt.s ft1,ft4"));
	T("flwuse",  LOOP("flw ft0,0(%[p])\nfadd.s ft1,ft0,ft0\nflw ft0,4(%[p])\nfadd.s ft2,ft0,ft0", [p]"r"(mem)));
	T("fsw",     LOOP("fsw ft4,0(%[p])\nfsw ft4,4(%[p])\nfsw ft4,8(%[p])\nfsw ft4,12(%[p])", [p]"r"(mem)));
	T("fcvtws",  LOOP("fcvt.w.s t1,ft4\nadd t2,t1,t1\nfcvt.w.s t1,ft5\nadd t2,t1,t1"));
	T("fcvtsw",  LOOP("fcvt.s.w ft0,t0\nfadd.s ft1,ft0,ft0\nfcvt.s.w ft2,t0\nfadd.s ft3,ft2,ft2"));
	T("fltuse",  LOOP("flt.s t1,ft4,ft5\nbnez t1,2f\n2:\nflt.s t1,ft5,ft4\nbnez t1,3f\n3:"));
	T("fmvxw",   LOOP("fmv.x.w t1,ft4\nadd t2,t1,t1\nfmv.x.w t1,ft5\nadd t2,t1,t1"));
	T("addfadd", LOOP("fadd.s ft0,ft4,ft5\nadd t1,t1,t0\nadd t1,t1,t0\nadd t1,t1,t0\nfadd.s ft0,ft0,ft5\nadd t1,t1,t0\nadd t1,t1,t0\nadd t1,t1,t0"));
	T("brtaken", LOOP("beqz zero,2f\nnop\n2:\nbeqz zero,3f\nnop\n3:"));
	T("brfwdnt", LOOP("bnez zero,2f\nnop\n2:\nbnez zero,3f\nnop\n3:"));
	T("call",    LOOP("jal ra,9f\nj 8f\n9:\nret\n8:"));
	ng_exit("done");
	return 0;
}
