// NEXTDOSVAULT: Command & Conquer's picture and pointer, in place of Vanilla
// Conquer's common/video_sdl2.cpp.  The game draws into 320 x 200 pictures of
// colour numbers; the visible one goes to the core's frame store when the game
// says that a picture is ready.  The pointer is drawn into the frame store by
// the interrupt, 60 times a second, so it moves smoothly whatever the game does.
// GPL-3.0 or later
// NEXT: -O2
#include "next_cnc.h"
#include "common/gbuffer.h"
#include "common/palette.h"
#include "common/video.h"
#include "common/settings.h"
#include "common/wwmouse.h"
#include <malloc.h>
#include <string.h>

enum { W = 320, H = 200, CUR = 32 };
volatile int next_mx = W / 2, next_my = H / 2;

class SurfaceMonitorClassNext : public SurfaceMonitorClass
{
public:
	void Restore_Surfaces() {}
	void Set_Surface_Focus(bool) {}
	void Release() {}
};
static SurfaceMonitorClassNext surfaces;
SurfaceMonitorClass &AllSurfaces = surfaces;
SurfaceMonitorClass::SurfaceMonitorClass() { SurfacesRestored = false; }

// ------------------------------------------------------------ surfaces
class NextSurface;
static NextSurface *front;
static uint8_t *front_pixels;
static bool changed = true;

class NextSurface : public VideoSurface
{
public:
	uint8_t *pixels;
	int w, h;
	NextSurface(int w_, int h_, GBC_Enum flags) : w(w_), h(h_)
	{
		pixels = (uint8_t *) memalign(32, w * h);
		if (!pixels) ng_exit("No memory for the picture");
		memset(pixels, 0, w * h);
		if (flags & GBC_VISIBLE) { front = this; front_pixels = pixels; }
	}
	~NextSurface()
	{
		if (front == this) { front = nullptr; front_pixels = nullptr; }
		free(pixels);
	}
	void *GetData() const { return pixels; }
	int GetPitch() const { return w; }
	bool IsAllocated() const { return false; }      // (as SDL's: "false" is what the game wants to hear)
	void AddAttachedSurface(VideoSurface *) {}
	bool IsReadyToBlit() { return true; }
	bool LockWait() { if (front == this) changed = true; return true; }
	bool Unlock() { return true; }
	void Blt(const Rect &to, VideoSurface *from, const Rect &at, bool)
	{
		NextSurface *s = (NextSurface *) from;
		int x = to.X, y = to.Y, sx = at.X, sy = at.Y, n = at.Width, rows = at.Height;
		if (sx < 0) { n += sx; x -= sx; sx = 0; }
		if (sy < 0) { rows += sy; y -= sy; sy = 0; }
		if (x < 0) { n += x; sx -= x; x = 0; }
		if (y < 0) { rows += y; sy -= y; y = 0; }
		if (n > s->w - sx) n = s->w - sx;
		if (n > w - x) n = w - x;
		if (rows > s->h - sy) rows = s->h - sy;
		if (rows > h - y) rows = h - y;
		if (n <= 0 || rows <= 0) return;
		if (front == this) changed = true;
		int step = 1;
		if (s == this && y > sy) { y += rows - 1; sy += rows - 1; step = -1; }  // (the map moves within the picture)
		while (rows--) {
			memmove(pixels + y * w + x, s->pixels + sy * s->w + sx, n);
			y += step; sy += step;
		}
	}
	void FillRect(const Rect &r, unsigned char colour)
	{
		int x = r.X, y = r.Y, n = r.Width + 1, rows = r.Height + 1;
		if (x < 0) { n += x; x = 0; }
		if (y < 0) { rows += y; y = 0; }
		if (n > w - x) n = w - x;
		if (rows > h - y) rows = h - y;
		if (n <= 0) return;
		if (front == this) changed = true;
		for (; rows > 0; rows--, y++) memset(pixels + y * w + x, colour, n);
	}
};

Video::Video() {}
Video::~Video() {}
Video &Video::Shared() { static Video video; return video; }
VideoSurface *Video::CreateSurface(int w, int h, GBC_Enum flags) { return new NextSurface(w, h, flags); }

// ------------------------------------------------------------ the pointer
static const uint8_t *volatile cur_raw;
static volatile int cur_w, cur_h, cur_hx, cur_hy;
static volatile bool cur_new, showing;
static int at_x, at_y, at_w, at_h;             // where it is in the frame store (at_w 0: nowhere)
static bool now_shown;

void Set_Video_Cursor(void *cursor, int w, int h, int hotx, int hoty)
{
	const uint32_t s = next_irq_off();
	cur_raw = (const uint8_t *) cursor;
	cur_w = w; cur_h = h; cur_hx = hotx; cur_hy = hoty;
	cur_new = true;
	next_irq_back(s);
}
// (interrupts off)
static void pointer_erase(void)
{
	if (at_w && front_pixels)
		for (int y = at_y; y < at_y + at_h; y++)
			for (int x = at_x; x < at_x + at_w; x++) NG_FRAME[y * W + x] = front_pixels[y * W + x];
	at_w = 0;
}
static void pointer_put(void)
{
	const uint8_t *p = cur_raw;
	if (!p || !front_pixels || !now_shown) return;
	int x = next_mx - cur_hx, y = next_my - cur_hy, w = cur_w, h = cur_h;
	const int pitch = w;
	if (x < 0) { p -= x; w += x; x = 0; }
	if (y < 0) { p -= y * pitch; h += y; y = 0; }
	if (w > W - x) w = W - x;
	if (h > H - y) h = H - y;
	if (w <= 0 || h <= 0) return;
	for (int r = 0; r < h; r++)
		for (int c = 0; c < w; c++) if (p[r * pitch + c]) NG_FRAME[(y + r) * W + x + c] = p[r * pitch + c];
	at_x = x; at_y = y; at_w = w; at_h = h;
}
void next_pointer_draw(void)
{
	static int last_x = -1, last_y;
	const bool want = !Get_Mouse_State();
	if (showing) return;                            // (the picture is just being copied)
	if (next_mx == last_x && next_my == last_y && !cur_new && want == now_shown) return;
	last_x = next_mx; last_y = next_my; cur_new = false;
	pointer_erase();
	now_shown = want;
	pointer_put();
}
void next_pointer_move(int dx, int dy)
{
	const int x = next_mx + dx, y = next_my + dy;
	next_mx = x < 0 ? 0 : x > W - 1 ? W - 1 : x;
	next_my = y < 0 ? 0 : y > H - 1 ? H - 1 : y;
}
void Get_Video_Mouse(int &x, int &y) { x = next_mx; y = next_my; }
void Move_Video_Mouse(float dx, float dy) {}
void Get_Video_Scale(float &x, float &y) { x = y = 1; }
void Set_Video_Cursor_Clip(bool) {}

// ------------------------------------------------------------ the picture
void Video_Render_Frame(void)
{
	static uint32_t last;
	static uint32_t settings;
	if (!front_pixels) return;
	ng_check_code(1);
	// (a changed setting of the menu, brightness, comes with a picture)
	if (!changed && settings == NG_SETTINGS) return;
	if (NG_US - last < 15000) return;               // (no more often than the screen: it stays "changed")
	last = NG_US;
	settings = NG_SETTINGS;
	changed = false;
	showing = true;
	ng_show(front_pixels, 0);
	if (next_perf) next_perf_draw();
	next_draw_us += NG_US - last;
	const uint32_t s = next_irq_off();
	at_w = 0;
	pointer_put();
	showing = false;
	next_irq_back(s);
}

void Set_DD_Palette(void *palette)
{
	const uint8_t *p = (const uint8_t *) palette;
	uint8_t rgb[768];
	for (int i = 0; i < 768; i++) rgb[i] = (p[i] & 63) << 2 | (p[i] & 63) >> 4;
	ng_palette(rgb);
}

bool Set_Video_Mode(int, int, int) { return true; }
void Reset_Video_Mode(void) {}
void Toggle_Video_Fullscreen() {}
unsigned int Get_Free_Video_Memory(void) { return 1000000000; }
unsigned Get_Video_Hardware_Capabilities(void) { return VIDEO_BLITTER; }
void Wait_Vert_Blank(void) { const uint32_t t = NG_US; while ((NG_VBLANK & 1) && NG_US - t < 25000) ; while (!(NG_VBLANK & 1) && NG_US - t < 25000) ; }
void Wait_Blit(void) {}
