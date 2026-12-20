// NEXTDOSVAULT: a check of Fade to Black's 3D maths as the Pi's program runs it
// (game/fadeblack/geo_pi.h, built for the Pi as pilink.c is), under qemu-arm:
//   NG_PIDUMP=k ngemu ...      (writes pistore.bin, piring.txt, pires.bin)
//   pi/build.sh test           (builds pi/build/geotest)
//   qemu-arm pi/build/geotest pistore.bin <words> pires_arm.bin [<buffer>]
// then compare pires.bin and pires_arm.bin (sim/geocmp.py).
// GPL-3.0
#include <stdint.h>
#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, size_t n) { memset(d, 0, n); }
#define GEO_PI_RUN
#include "../game/fadeblack/geo_pi.h"

static long sys6(long n, long a, long b, long c, long d, long e, long f)
{
	register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c;
	register long r3 __asm__("r3") = d, r4 __asm__("r4") = e, r5 __asm__("r5") = f;
	register long r7 __asm__("r7") = n;
	__asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
	return r0;
}
static uint32_t num(const char *s) { uint32_t v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }

int main(uint32_t *sp)
{
	char **argv = (char **)(sp + 1);
	if (sp[0] < 4) return 2;
	const uint32_t size = 64u << 20;
	uint8_t *store = (uint8_t *)sys6(192, 0, size, 3, 0x22, -1, 0);
	long fd = sys6(5, (long)argv[1], 0, 0, 0, 0, 0);
	if (fd < 0) return 3;
	for (uint32_t at = 0; at < size; ) { long r = sys6(3, fd, (long)(store + at), size - at, 0, 0, 0); if (r <= 0) break; at += r; }
	const uint32_t buf = sp[0] > 4 ? num(argv[4]) : 0;      // (the batch's buffer: piring.txt's second number)
	const uint32_t pages = geo_pi_run(store, size - 1, num(argv[2]), buf);
	fd = sys6(5, (long)argv[3], 01 | 0100 | 01000, 0644, 0, 0, 0);
	if (fd < 0) return 4;
	if (!(pages & GEO_ANSWER_BAD)) sys6(4, fd, (long)(store + (buf ? GEO_RES1 : GEO_RES)), pages * 4096, 0, 0, 0);
	return pages & GEO_ANSWER_BAD ? 1 : 0;
}

__attribute__((naked, noreturn)) void _start(void)
{
	__asm__ volatile("mov r0, sp\n" "bl main\n" "mov r7, #1\n" "svc #0\n");
}
