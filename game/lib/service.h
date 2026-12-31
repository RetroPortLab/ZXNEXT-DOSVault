// NEXTDOSVAULT: between a game program and the control CPU.  Both sides include
// this (game/lib/ngame.c, fw/serve.c, fw/games.c).
#ifndef SERVICE_H
#define SERVICE_H

#include <stdint.h>

// ---- a program's first 2 KB (game/lib/crt0.S)
#define GH_MAGIC   0x4D41474Eu          // "NGAM"
#define GH_SAVES_BY_EXT 2
#define GH_NET 4
#define GH_CLASS 8
#define GH_DM 16
#define GH_PAGER 32                     // (0.23) uses the Pi memory pager: the menu starts the Pi's program first
typedef struct {
	uint32_t jump;
	uint32_t magic;
	uint32_t contract;              // game_sys.v's CONTRACT it was made for
	uint32_t bytes;                 // the program file's size
	uint32_t flags;                 // [0] takes add-on files (PWADs), [1] the saves' folder is named after
	                                // the data file's extension, as its name is always the same,
	                                // [2] can be played over the internet, [3] as one of Hexen's three
	                                // classes, [4] only as a deathmatch, [5] uses the Pi memory pager
	uint32_t spare[3];
	char     title[32];             // shown in the menu
	char     dir[32];               // its folder on the card: "/nextdosvault/doom"
	char     addon_ext[16];         // the add-ons' extension: ".wad"
	char     spare2[16];
	char     files[512];            // "name:what to call it;name:...": a game is offered for each found
	char     actions[512];          // what a pad's buttons can do: "Jump=354;..." is a label, the key it
	                                // sends (two hex digits, set 1, bit 7: an extended key) and its
	                                // button at first: 0-7 B C Z Y X A Start Mode, 8-F the same with
	                                // Strafe (the one with key 38) held, - none.  None of these: games.c's
	char     args[896];             // written by the menu: "key=value\n" lines
} game_header;                          // 0x800 bytes: the code follows

// ---- a request: the game fills one in and writes its address to 0x20
enum { RQ_OPEN = 1, RQ_READ, RQ_WRITE, RQ_CLOSE, RQ_DELETE, RQ_LOG, RQ_EXIT, RQ_DIR };
typedef struct {
	uint32_t op;
	int32_t  h;                     // the file (given back by RQ_OPEN)
	uint32_t at;                    // READ, WRITE: where in the file; OPEN: the mode
	uint32_t mem;                   // READ, WRITE: the SRAM address; OPEN, DELETE, LOG, EXIT: the text's
	                                // DIR (1.00): n bytes that hold a folder's path and get its files' names, each
	                                // ended by a 0, from the at-th on (top bit: its folders' names instead), as many as fit: the result is how many
	uint32_t n;                     // READ, WRITE: bytes
	int32_t  result;                // < 0: FatFs's error, negated
	uint32_t size;                  // OPEN: the file's
} game_request;

#endif
