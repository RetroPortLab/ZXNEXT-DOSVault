#ifndef GAMES_H
#define GAMES_H

#define VAULT "/NEXTDOSVault"           // every game's folder is in here, with the settings (0.37: spelt so)
#include <stdint.h>

// ---- the games found (games.c)
#define GAMES_MAX 32
#define BINS_MAX  24
typedef struct {
	uint8_t bin;               // its program: bin_name[]
	uint8_t addons : 1;        // takes add-on files (PWADs)
	uint8_t pager : 1;         // uses the Pi memory pager (GH_PAGER)
	uint8_t net;               // GH_NET: can be played over the internet, GH_CLASS, GH_DM
	char    title[26];         // shown in the list
	char    id[24];            // its data file's name ("doom2.wad", "atlantis/atlantis.000"), or "*": none needed
} game_t;
extern game_t game[GAMES_MAX];
extern int games_n;
extern uint8_t debug;                               // debug=1 in nextdosvault.cfg: the test programs too
extern char bin_name[BINS_MAX][16];

void games_scan(void);                              // the programs on the card and the data files there are for them
int  games_with_data(void);                         // how many of them aren't just a program
int  game_find(const char *bin, const char *id);    // its place in the list, or -1
// the program into the SRAM with its arguments, ready to run; 0 and a reason if it can't be
extern const char *gm_file;                         // the instruments for General MIDI music, or 0: the AdLib
extern const char *net_server, *net_player;         // the game server to join (0: one player) and one's name there
extern uint8_t net_kind, net_skill, net_level, net_class, net_room, net_tags;      // what is played, if this is the first player there
int  game_load(int g, const char *const *addon, int addons, const char **why);

// ---- the chosen game's actions for a pad's buttons
#define ACTS_MAX 32
extern int acts_n;
extern uint8_t act_key[ACTS_MAX];                   // PC scan code, set 1, bit 7: an extended key
extern uint8_t act_btn[ACTS_MAX];                   // input.h: 0-7, 8-15 with Strafe's held, NO_BUTTON
const char *act_name(int a);
int  act_of(int btn);                               // the action that has a button, or -1
int  act_strafe(void);                              // Strafe's button, or NO_BUTTON
void act_default(void);
// game g's actions (g < 0: none), and the file its own settings are in ("": none)
void game_own(int g, char *cfg, int n);

// ---- what a running game asks for (serve.c)
extern char log_line[34];                           // the game's last line of text
void serve_start(void);                             // forget all files, start the log
void serve_stop(void);
void serve_poll(void);
int  serve_exited(char *why, int n);                // the game ended itself (once); why: its text

#endif
