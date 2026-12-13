/* NEXTDOSVAULT: the start, the time, the mouse, the pads and the keys for
   Theme Park (OpenTP)
   GPL-3.0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "next_tp.h"
#include "music.h"

__attribute__((used)) void abort(void) { ng_exit("abort"); }
__attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what)
{
    static char t[100];
    const char *f = strrchr(file, '/');
    snprintf(t, sizeof t, "%s line %d: %s", f ? f + 1 : file, line, what);
    ng_exit(t);
}

static Game G;
static char saves[200] = "/nextdosvault/themepark", data[220];

/* ------------------------------------------------------------ interrupts */
static void irq(uint32_t cause)
{
    if (cause == 7) { NG_TIMER_ACK = 1; tp_music_irq(); }
    else tp_mixer_irq();
}
void tp_irq_start(void)
{
    if (ng_irq) return;
    ng_irq = irq;
    __asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       /* of the outside ones, the sound's */
    ng_irq_on((1 << 7) | (1 << 11));
}

/* ------------------------------------------------------------ picture and time */
uint32_t tp_ms(void) { return NG_MS; }
void tp_show(const uint8_t *pixels, const uint8_t *rgb)
{
    static uint8_t have[768]; static int any;
    if (!any || memcmp(have, rgb, 768)) { memcpy(have, rgb, 768); any = 1; ng_palette(rgb); }
    ng_show(pixels, 0);
}

/* ------------------------------------------------------------ what is kept from one day to the next */
static void cfg_path(char *p, size_t n) { snprintf(p, n, "%s/themepark.cfg", saves); }
void tp_settings_save(const Game *g)
{
    char p[260]; cfg_path(p, sizeof p);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "music=%d\nsounds=%d\nvolume=%d\nadviser=%d\nbus=%d\nname=%s\nnick=%s\npark=%s\nage=%d\n",
            music_mode(g->music) != MUSIC_OFF, music_sfx_enabled(g->music), music_volume(g->music), !g->lg_adv_off, g->bus_manual,
            g->np_name, g->np_nick, g->np_park, g->np_age);
    fclose(f);
}
static void settings_load(Game *g)
{
    char p[260], l[80];
    strcpy(g->np_name, "PLAYER"); strcpy(g->np_nick, "PLAYER"); strcpy(g->np_park, "MY PARK"); g->np_age = 18;
    cfg_path(p, sizeof p);
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(l, sizeof l, f)) {
        char *v = strchr(l, '='); if (!v) continue;
        *v++ = 0; v[strcspn(v, "\r\n")] = 0;
        int n = atoi(v);
        if (!strcmp(l, "music") && !n) music_set_mode(g->music, MUSIC_OFF);
        else if (!strcmp(l, "sounds")) music_sfx_enable(g->music, n);
        else if (!strcmp(l, "volume")) music_set_volume(g->music, n);
        else if (!strcmp(l, "adviser")) g->lg_adv_off = !n;
        else if (!strcmp(l, "bus")) g->bus_manual = n;
        else if (!strcmp(l, "age")) g->np_age = n;
        else if (!strcmp(l, "name")) snprintf(g->np_name, sizeof g->np_name, "%s", v);
        else if (!strcmp(l, "nick") && v[0]) snprintf(g->np_nick, sizeof g->np_nick, "%s", v);
        else if (!strcmp(l, "park")) snprintf(g->np_park, sizeof g->np_park, "%s", v);
    }
    fclose(f);
}
static uint32_t kept(const Game *g)                     /* changes are kept as they are made: a Next is switched off, not quit */
{
    uint32_t s = g->np_age * 8 + g->lg_adv_off * 4 + music_sfx_enabled(g->music) * 2 + (music_mode(g->music) != MUSIC_OFF) + music_volume(g->music) * 4096;
    for (const char *c = g->np_name; *c; c++) s = s * 31 + *c;
    for (const char *c = g->np_nick; *c; c++) s = s * 31 + *c;
    for (const char *c = g->np_park; *c; c++) s = s * 31 + *c;
    return s;
}

/* ------------------------------------------------------------ input */
enum { LEFT_KEY = 0x52, RIGHT_KEY = 0x53 };             /* the keypad's 0 and full stop, and the pad: the mouse's buttons */
static const char letters[2][0x3A] = {
    "\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ",
    "\0\0" "!\"#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:@~\0|ZXCVBNM<>?\0*\0 " };
static uint8_t keymap[256];
static uint8_t mouse_b, key_b;                          /* buttons down: the mouse's, the keys' */
static uint16_t pad;                                    /* player 1's directions */
static int pad_held;

static void keys_init(void)
{
    static const uint8_t k[][2] = {
        { 0xCB, K_LEFT }, { 0xCD, K_RIGHT }, { 0xC8, K_UP }, { 0xD0, K_DOWN }, { 0x0F, K_TAB }, { 0xC9, K_PGUP }, { 0xD1, K_PGDN },
        { 0x1C, K_ENTER }, { 0x9C, K_ENTER }, { 0x01, K_ESC }, { 0x39, K_SPACE }, { 0x19, K_P }, { 0x21, K_F }, { 0x18, K_O },
        { 0x3B, K_F1 }, { 0x3C, K_F2 }, { 0x3D, K_F3 }, { 0x3E, K_F4 }, { 0x3F, K_F5 }, { 0x40, K_F6 }, { 0x41, K_F7 }, { 0x42, K_F8 },
        { 0x0D, K_PLUS }, { 0x4E, K_PLUS }, { 0x0C, K_MINUS }, { 0x4A, K_MINUS }, { 0x35, K_SLASH }, { 0xB5, K_SLASH },
        { 0x32, K_M }, { 0x31, K_N }, { 0x1F, K_S }, { 0x26, K_L }, { 0x30, K_B }, { 0x14, K_T }, { 0x2E, K_C }, { 0x2C, K_Z },
        { 0x1A, K_LBR }, { 0x1B, K_RBR }, { 0x09, K_8 } };
    memset(keymap, 0xFF, sizeof keymap);
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) keymap[k[i][0]] = k[i][1];
}
static void buttons(Game *g, int now)
{
    Ui *u = &g->ui;
    int ch = now & ~u->down;
    if (ch & 1) u->pressed = 1;
    if (ch & 2) u->rpressed = 1;
    if (u->down & ~now & 1) u->released = 1;
    u->down = now;
}
static void key(Game *g, int code, int down)
{
    Ui *u = &g->ui;
    int low = code & 0x7F, mod = low == 0x2A || low == 0x36 ? 1 : low == 0x1D ? 2 : low == 0x38 ? 4 : 0;
    if (mod && code != 0xAA) { if (down) g->kmod |= mod; else g->kmod &= ~mod; return; }
    if (code == LEFT_KEY || code == RIGHT_KEY) {
        int b = code == LEFT_KEY ? 1 : 2;
        if (down) key_b |= b; else key_b &= ~b;
        buttons(g, mouse_b | key_b);
        return;
    }
    /* a pad's directions move the mouse's pointer, the arrow keys the park */
    static const struct { uint8_t code; uint16_t bit; } dir[4] = { { 0xCD, NG_PAD_RIGHT }, { 0xCB, NG_PAD_LEFT }, { 0xD0, NG_PAD_DOWN }, { 0xC8, NG_PAD_UP } };
    for (int i = 0; i < 4; i++) if (dir[i].code == code && down && (pad & dir[i].bit)) return;
    if (down && code == 0x0E && u->backspace < 8) u->backspace++;
    if (down && code < 0x3A && !(g->kmod & 6)) {
        char c = letters[g->kmod & 1][code]; size_t n = strlen(u->typed);
        if (c && n < sizeof u->typed - 1) { u->typed[n] = c; u->typed[n + 1] = 0; }
    }
    if (keymap[code] != 0xFF) game_key(g, keymap[code], down);
}
static void move(Ui *u, int dx, int dy)
{
    u->mx += dx; u->my += dy;
    if (u->mx < 0) u->mx = 0; else if (u->mx > 639) u->mx = 639;
    if (u->my < 0) u->my = 0; else if (u->my > 399) u->my = 399;
}
static void input(Game *g)
{
    ng_event e;
    while (ng_event_get(&e)) {
        if (e.type == NG_EV_KEY) key(g, e.code & 0xFF, e.down);
        else if (e.type == NG_EV_MOUSE) { move(&g->ui, e.dx, -e.dy); mouse_b = e.buttons & 3; buttons(g, mouse_b | key_b); }
        else if (e.type == NG_EV_PAD) pad = e.pad & 15;
    }
}
static void pad_step(Ui *u)                             /* the longer it is held, the faster */
{
    if (!pad) { pad_held = 0; return; }
    int v = pad_held < 4 ? 2 : pad_held < 10 ? 6 : pad_held < 20 ? 10 : 14;
    pad_held++;
    move(u, pad & NG_PAD_RIGHT ? v : pad & NG_PAD_LEFT ? -v : 0, pad & NG_PAD_DOWN ? v : pad & NG_PAD_UP ? -v : 0);
}

int main(int argc, char **argv)
{
    Game *g = &G;
    const char *a;
    snprintf(data, sizeof data, "%s", (a = ng_arg("data", 0)) ? a : "/nextdosvault/themepark/main.exe");
    char *s = strrchr(data, '/'); if (s) strcpy(s, "/DATA");
    if ((a = ng_arg("saves", 0))) snprintf(saves, sizeof saves, "%s", a);
    keys_init();
    int r = game_init(g, data);
    if (r) ng_exit(r == -1 ? "The DATA folder of Theme Park is missing or not complete" : "MAIN.EXE is not Theme Park's DOS version");
    settings_load(g);
    char p[260]; snprintf(p, sizeof p, "%s/park.sav", saves);
    game_set_save_path(g, p);
    g->ui.mx = 320; g->ui.my = 200;
    for (int i = 0; (a = ng_arg("arg", i)); i++) {       /* (for tests) */
        if (!strcmp(a, "demo")) game_demo(g);
        if (!strncmp(a, "neg", 3)) G.w.neg_req = atoi(a + 3);
        if (!strncmp(a, "clock", 5)) G.w.clock = atoi(a + 5);
        if (!strncmp(a, "money", 5)) G.w.park.money = atoi(a + 5);
        if (!strncmp(a, "song", 4)) music_play(g->music, atoi(a + 4));
        if (!strncmp(a, "sfx", 3)) music_sfx(g->music, atoi(a + 3), 0);
        if (!strncmp(a, "film", 4)) { extern int game_film(Game *, int); game_film(g, atoi(a + 4)); }
    }
    uint32_t have = kept(g), t = NG_MS * 3, n = 0;       /* 30 steps a second: 100 thirds of a ms */
    for (;;) {
        input(g);
        int steps = (int)(NG_MS * 3 - t) / 100;
        if (steps < 1) continue;
        if (steps > 5) { t = NG_MS * 3 - 100; steps = 1; } else if (steps > 4) steps = 4;
        t += steps * 100;
        for (int i = 0; i < steps; i++) {
            LF_skip = i < steps - 1;
            pad_step(&g->ui);
            game_frame(g);
            g->ui.pressed = g->ui.rpressed = g->ui.released = 0;
        }
        if (g->screen == SCREEN_GAME) { g->ui.typed[0] = 0; g->ui.backspace = 0; }
        if (g->quit) { tp_settings_save(g); ng_exit(0); }
        if (n % 256 == 255 && ng_arg("mem", 0)) { extern void *_sbrk(int); extern char _end[]; char t[60]; snprintf(t, sizeof t, "memory: to %u KB", (unsigned)_sbrk(0) >> 10); ng_log(t); }    /* (for tests) */
        if (++n % 64 == 0 && kept(g) != have) { have = kept(g); tp_settings_save(g); }
    }
}