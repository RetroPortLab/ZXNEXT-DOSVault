// NEXTDOSVAULT: Red Alert: what cnc/next_main.cpp and cnc/next_net.cpp have to
// know of the game.  (Command & Conquer's: ../../cnc/td/next_game.h)
// GPL-3.0 or later
#ifndef NEXT_GAME_H
#define NEXT_GAME_H
#define NEXT_GAME_DIR  "/nextdosvault/redalert"
#define NEXT_GAME_NAME "Red Alert"
#define NEXT_NET_NAME  "RA1"                    // (another digit: a game that can't play with this one)
enum { NEXT_KEEP_KB = 700 };                     // SRAM kept for the many small blocks
enum { NEXT_FOLDERS = 16 };                      // (that the game asks for)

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
static bool next_cd_there(const char *path) { return next_on_card((std::string(path) + "/main.mix").c_str()); }
static bool in_game(const char *name) { return next_on_card((std::string(next_dir) + "/" + name).c_str()); }
extern "C" void next_trap_start(void);            // (words at any address: ../next_align.c)
static void next_check_files(void)              // (the game itself would stop without a word)
{
	next_trap_start();
	if (!in_game("redalert.mix")) ng_exit("redalert.mix is missing from the redalert folder");
	if (!in_game("allied/main.mix") && !in_game("soviet/main.mix") && !in_game("main.mix"))
		ng_exit("MAIN.MIX is missing: see README.md");
}
#else
#include "msgbox.h"
// what the network says while it gets ready, over the title picture
static void next_net_show(const char *what)
{
	Hide_Mouse();
	Load_Title_Page();
	CCPalette.Set();
	Dialog_Box(40, 70, 240, 50);
	Fancy_Text_Print(what, 160, 84, GadgetClass::Get_Color_Scheme(), TBLACK, TPF_CENTER | TPF_TEXT);
	Fancy_Text_Print("BREAK: go back", 160, 102, GadgetClass::Get_Color_Scheme(), TBLACK, TPF_CENTER | TPF_TEXT);
	Show_Mouse();
	Call_Back();
}
#endif
#endif
