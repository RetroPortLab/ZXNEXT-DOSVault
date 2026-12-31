// NEXTDOSVAULT: Descent's picture and its clock.  The engine draws into a
// picture of 320 x 200 (the map: 320 x 400, shown at half its height), which
// goes to the core's frame store when the engine presents it.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "platform/platform.h"
#include "platform/timer.h"
#include "misc/error.h"
#include <malloc.h>

// ------------------------------------------------------------ the clock
static volatile uint32_t us_high, us_last;
uint64_t I_GetUS()
{
	const uint32_t s = next_irq_off();
	const uint32_t t = NG_US;
	if (t < us_last) us_high = us_high + 1;
	us_last = t;
	const uint64_t all = (uint64_t) us_high << 32 | t;
	next_irq_back(s);
	return all;
}
void timer_init() {}
fix timer_get_fixed_seconds()
{
	const uint64_t t = I_GetUS();
	enum { K = 281474977 };                         // 0.065536 * 2^32
	return (uint32_t) (t >> 32) * (uint32_t) K + (uint32_t) ((uint64_t) (uint32_t) t * K >> 32);
}
fix timer_get_approx_seconds() { return timer_get_fixed_seconds(); }
uint32_t I_GetMS() { return NG_MS; }
uint32_t I_GetTicks() { return (uint64_t) NG_MS * 18 / 1000; }
uint32_t next_slept_us;
void I_DelayUS(uint64_t us)
{
	const uint32_t t = NG_US, n = (uint32_t) us;
	if (us >> 31) return;
	while (NG_US - t < n) ;
	next_slept_us += n;
}
void I_Delay(int ms) { I_DelayUS(ms * 1000); }
static uint32_t mark;
void I_MarkStart() { mark = NG_US; }
void I_MarkEnd(uint64_t us) { const uint32_t t = NG_US; while (NG_US - mark < (uint32_t) us) ; next_slept_us += NG_US - t; }

// ------------------------------------------------------------ the picture
extern uint8_t *gr_video_memory;
uint8_t next_screen[320 * 400] __attribute__((aligned(32)));
int next_perf;
uint32_t next_draw_us;
static uint8_t pal[768];                        // 6 bits a colour, as the engine asks for it back
static bool pal_new;

int WindowWidth = 320, WindowHeight = 200, BestFit, Fullscreen, SwapInterval;
bool NoOpenGL = true;
int plat_init() { return 0; }
int plat_read_chocolate_cfg() { return 0; }
void plat_save_chocolate_cfg() {}
int plat_create_window() { return 0; }
void plat_close_window() {}
void plat_close() {}
void plat_update_window() {}
void plat_display_error(const char *text) { while (*text == '\n') text++; ng_exit(text); }
int plat_check_gr_mode(int mode) { return mode == SM_320x200C || mode == SM_320x400U ? 0 : 11; }
int plat_set_gr_mode(int) { return 0; }

void plat_write_palette(int start, int end, uint8_t *d)
{
	memcpy(pal + start * 3, d, (end - start + 1) * 3);
	pal_new = true;
	// (a flash of the ship's palette comes with the next picture; a menu's fade shows each step)
}
void plat_blank_palette() { memset(pal, 0, sizeof pal); pal_new = true; }
void plat_read_palette(uint8_t *d) { memcpy(d, pal, sizeof pal); }
void plat_wait_for_vbl() { I_MarkEnd(US_70FPS); I_MarkStart(); }

static void half_height(void)
{
	// (thin lines of the map may be on either of two rows)
	static NEXT_IN_PI uint8_t row[320 * 200] __attribute__((aligned(32)));
	const uint32_t *a = (const uint32_t *) next_screen;
	uint32_t *q = (uint32_t *) row;
	for (int y = 0; y < 200; y++, a += 80) for (int x = 0; x < 80; x++, a++) {
		const uint32_t u = a[0], v = a[80];
		uint32_t m = (u | (u >> 1 & 0x7F7F7F7F)); m |= m >> 2 & 0x3F3F3F3F; m |= m >> 4 & 0x0F0F0F0F; m = (m & 0x01010101) * 255;
		*q++ = u | (v & ~m);
	}
	ng_show(row, 0);
}
void plat_present_canvas(int)
{
	const uint32_t t = NG_US;
	next_draw_finish();
	ng_check_code(1);
	if (pal_new) {
		uint8_t rgb[768];
		for (int i = 0; i < 768; i++) rgb[i] = (pal[i] & 63) << 2 | (pal[i] & 63) >> 4;
		pal_new = false;
		ng_palette(rgb);
	}
	if (grd_curscreen->sc_h == 400) half_height(); else ng_show(next_screen, 0);
	next_draw_us += NG_US - t;
	next_frame();
}
void plat_blit_canvas(grs_canvas *c)
{
	if (c->cv_bitmap.bm_type == BM_SVGA && c->cv_bitmap.bm_data != next_screen)
		memcpy(next_screen, c->cv_bitmap.bm_data, c->cv_bitmap.bm_w * c->cv_bitmap.bm_h);
}

// The canvas that the game draws its view into before it goes behind the
// cockpit: the half of the engine's video memory that only the map shows
struct _grs_canvas *next_canvas(int w, int h)
{
	grs_canvas *c = (grs_canvas *) malloc(sizeof(grs_canvas));
	if (w * h > 320 * 200) ng_exit("The view is too large");
	gr_init_canvas(c, next_screen + 320 * 200, BM_LINEAR, w, h);
	return c;
}
