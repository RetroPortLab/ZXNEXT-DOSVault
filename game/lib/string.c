// NEXTDOSVAULT: the memory and string functions.  The ones in the C library that
// comes with Vivado read words at any address, and the game CPU stops at one
// that isn't on a 4-byte line.  These keep to it.
// GPL-2.0 or later
#include <stddef.h>
#include <stdint.h>

#define ODD(p) ((uintptr_t)(p) & 3)
typedef uint32_t __attribute__((may_alias)) word;

void *memcpy(void *restrict to, const void *restrict from, size_t n)
{
	uint8_t *d = to; const uint8_t *s = from;
	if (n >= 12) {
		while (ODD(d)) { *d++ = *s++; n--; }
		word *w = (word *)d;
		if (!ODD(s)) {
			const word *v = (const word *)s;
			for (; n >= 32; n -= 32, w += 8, v += 8) {
				uint32_t a = v[0], b = v[1], c = v[2], e = v[3], f = v[4], g = v[5], h = v[6], i = v[7];
				w[0] = a; w[1] = b; w[2] = c; w[3] = e; w[4] = f; w[5] = g; w[6] = h; w[7] = i;
			}
			for (; n >= 4; n -= 4) *w++ = *v++;
			s = (const uint8_t *)v;
		} else {
			// (words put together from two)
			int r = 8 * ODD(s), l = 32 - r;
			const word *v = (const word *)(s - ODD(s));
			uint32_t a = *v++;
			for (; n >= 4; n -= 4) { uint32_t b = *v++; *w++ = a >> r | b << l; a = b; s += 4; }
		}
		d = (uint8_t *)w;
	}
	while (n--) *d++ = *s++;
	return to;
}

void *memmove(void *to, const void *from, size_t n)
{
	uint8_t *d = to; const uint8_t *s = from;
	if (d == s || !n) return to;
	if (d < s || d >= s + n) {
		if (d + 4 <= s || d >= s + n) return memcpy(to, from, n);       // (memcpy goes upwards, a word at a time at the least)
		while (n--) *d++ = *s++;
		return to;
	}
	d += n; s += n;
	if (!ODD((uintptr_t)d ^ (uintptr_t)s)) {
		while (n && ODD(d)) { *--d = *--s; n--; }
		for (; n >= 4; n -= 4) { d -= 4; s -= 4; *(word *)d = *(const word *)s; }
	}
	while (n--) *--d = *--s;
	return to;
}

void *memset(void *to, int c, size_t n)
{
	uint8_t *d = to;
	if (n >= 12) {
		uint32_t v = (uint8_t)c * 0x01010101u;
		while (ODD(d)) { *d++ = c; n--; }
		word *w = (word *)d;
		for (; n >= 16; n -= 16, w += 4) { w[0] = v; w[1] = v; w[2] = v; w[3] = v; }
		for (; n >= 4; n -= 4) *w++ = v;
		d = (uint8_t *)w;
	}
	while (n--) *d++ = c;
	return to;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const uint8_t *p = a, *q = b;
	if (!ODD(p) && !ODD(q)) while (n >= 4 && *(const word *)p == *(const word *)q) { p += 4; q += 4; n -= 4; }
	for (; n--; p++, q++) if (*p != *q) return *p - *q;
	return 0;
}

void *memchr(const void *a, int c, size_t n)
{
	for (const uint8_t *p = a; n--; p++) if (*p == (uint8_t)c) return (void *)p;
	return 0;
}

size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
size_t strnlen(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b) { a++; b++; }
	return *(const uint8_t *)a - *(const uint8_t *)b;
}
int strncmp(const char *a, const char *b, size_t n)
{
	for (; n--; a++, b++) if (*a != *b || !*a) return *(const uint8_t *)a - *(const uint8_t *)b;
	return 0;
}
char *strcpy(char *restrict d, const char *restrict s) { char *r = d; while ((*d++ = *s++)) ; return r; }
char *stpcpy(char *restrict d, const char *restrict s) { while ((*d = *s++)) d++; return d; }
char *strncpy(char *restrict d, const char *restrict s, size_t n)
{
	size_t i = 0;
	for (; i < n && s[i]; i++) d[i] = s[i];
	for (; i < n; i++) d[i] = 0;
	return d;
}
char *strcat(char *restrict d, const char *restrict s) { strcpy(d + strlen(d), s); return d; }
char *strncat(char *restrict d, const char *restrict s, size_t n)
{
	char *p = d + strlen(d);
	while (n-- && *s) *p++ = *s++;
	*p = 0;
	return d;
}
char *strchr(const char *s, int c)
{
	for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; }
}
char *strrchr(const char *s, int c)
{
	const char *r = 0;
	for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; }
}
