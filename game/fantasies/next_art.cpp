// NEXTDOSVAULT: the pictures in Pinball Fantasies' programs, Deluxe Paint's
// (after Pinball Fantasies Encore's data/IffImage.cpp)
// GPL-3.0 or later
#include "next_pinball.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int be16(const uint8_t *p) { return p[0] << 8 | p[1]; }

const uint8_t *next_find_picture(const uint8_t *p, const uint8_t *end)
{
	for (; p + 12 < end; p++)
		if (*p == 'F' && !memcmp(p, "FORM", 4) && (!memcmp(p + 8, "ILBM", 4) || !memcmp(p + 8, "PBM ", 4))) return p;
	return nullptr;
}

// a row's bytes out of the packed body (ByteRun1: runs may go on over the rows' ends)
struct Unpack {
	const uint8_t *p, *end; int left = 0, same = -1; bool packed;
	int next()
	{
		if (!packed) return p < end ? *p++ : -1;
		while (!left) {
			if (p >= end) return -1;
			int n = *p++;
			if (n < 128) { left = n + 1; same = -1; }
			else if (n > 128) { if (p >= end) return -1; left = 257 - n; same = *p++; }
		}
		left--;
		return same >= 0 ? same : p < end ? *p++ : -1;
	}
};

bool next_picture(const uint8_t *p, const uint8_t *end, Picture &o, uint8_t *to, int most)
{
	if (p + 12 > end || memcmp(p, "FORM", 4)) return false;
	const bool chunky = p[8] == 'P';
	if (p + 8 + be32(p + 4) < end) end = p + 8 + be32(p + 4);
	const uint8_t *body = nullptr, *body_end = nullptr;
	int planes = 0, masking = 0, packed = 0;
	o.w = o.h = o.colours = 0;
	for (p += 12; p + 8 <= end; ) {
		uint32_t n = be32(p + 4);
		const uint8_t *c = p + 8;
		if (n > (uint32_t)(end - c)) n = end - c;
		if (!memcmp(p, "BMHD", 4)) { o.w = be16(c); o.h = be16(c + 2); planes = c[8]; masking = c[9]; packed = c[10]; }
		else if (!memcmp(p, "CMAP", 4)) { o.colours = n / 3 > 256 ? 256 : n / 3; memcpy(o.rgb, c, o.colours * 3); }
		else if (!memcmp(p, "BODY", 4)) { body = c; body_end = c + n; }
		p = c + n + (n & 1);
	}
	if (!body || o.w <= 0 || o.w > 640 || planes > 8) return false;
	if (o.h > most) o.h = most;
	o.pixels = to ? to : (uint8_t *)next_alloc(o.w * o.h);
	Unpack u{body, body_end};
	u.packed = packed == 1;
	const int bytes = chunky ? (o.w + 1) & ~1 : (o.w + 15) / 16 * 2;
	const int rows = chunky ? 1 : planes + (masking == 1);
	for (int y = 0; y < o.h; y++) {
		uint8_t *out = o.pixels + y * o.w;
		if (!chunky) memset(out, 0, o.w);
		for (int pl = 0; pl < rows; pl++)
			for (int i = 0; i < bytes; i++) {
				int b = u.next();
				if (b < 0) { o.h = y; return y > 0; }       // (one of TABLE4's says it is higher than it is)
				if (chunky) { if (i < o.w) out[i] = b; }
				else if (pl < planes) for (int x = 0; x < 8 && i * 8 + x < o.w; x++) if (b & 0x80 >> x) out[i * 8 + x] |= 1 << pl;
			}
	}
	return true;
}
