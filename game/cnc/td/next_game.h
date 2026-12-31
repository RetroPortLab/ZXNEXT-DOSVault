// NEXTDOSVAULT: Command & Conquer: what next_main.cpp and next_net.cpp have to
// know of the game.  (Red Alert's: ../../redalert/ra/next_game.h)
// GPL-3.0 or later
#ifndef NEXT_GAME_H
#define NEXT_GAME_H
#define NEXT_GAME_DIR  "/nextdosvault/cnc"
#define NEXT_GAME_NAME "Command & Conquer"
#define NEXT_NET_NAME  "CN1"                    // (another digit: a game that can't play with this one)
enum { NEXT_KEEP_KB = 96 };                     // SRAM kept for the many small blocks
enum { NEXT_FOLDERS = 4 };                      // (that the game asks for)

#ifndef NEXT_GAME_NET
#include <string>
#include <string.h>
#include <stdio.h>
static bool next_on_card(const char *path)
{
	const int h = ng_open(path, NG_RD);
	if (h >= 0) ng_close(h);
	return h >= 0;
}
static bool next_cd_there(const char *path)
{
	if (next_on_card((std::string(path) + "/general.mix").c_str())) return true;
	// (a copy of one CD, all in the game's folder, does for either side)
	return !strstr(path, "covertops") && next_on_card((std::string(next_dir) + "/general.mix").c_str());
}
static bool in_game(const char *name) { return next_on_card((std::string(next_dir) + "/" + name).c_str()); }
static void next_check_files(void)              // (the game itself would stop without a word)
{
	static const char *const need[] = { "conquer.mix", "local.mix", "transit.mix", "sounds.mix", "speech.mix", "temperat.mix", "desert.mix", "winter.mix" };
	static char t[80];
	for (const char *n : need) if (!in_game(n)) {
		snprintf(t, sizeof(t), "%s is missing from the cnc folder", n);
		ng_exit(t);
	}
	if (!in_game("gdi/general.mix") && !in_game("nod/general.mix") && !in_game("general.mix"))
		ng_exit("GENERAL.MIX is missing: see README.md");
}
#else
// what the network says while it gets ready, over the title picture
static void next_net_show(const char *what)
{
	Hide_Mouse();
	Load_Title_Screen(TitlePicture, &HidPage, Palette);
	Blit_Hid_Page_To_Seen_Buff();
	Dialog_Box(40, 70, 240, 50);
	Fancy_Text_Print(what, 160, 84, CC_GREEN, TBLACK, TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
	Fancy_Text_Print("BREAK: go back", 160, 102, CC_GREEN, TBLACK, TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
	Show_Mouse();
	Call_Back();
}
#endif
#endif
