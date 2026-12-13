// NEXTDOSVAULT: what Duke Nukem 3D asks of the system it runs on (this stands in
// for the project's own file of this name)
// GPL-2.0 or later
#ifndef Duke3D_unix_compat_h
#define Duke3D_unix_compat_h

#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>

#define kmalloc(x) malloc(x)
#define kkmalloc(x) malloc(x)
#define kfree(x) free(x)
#define kkfree(x) free(x)

#undef FP_OFF
#define FP_OFF(x) ((int32_t) (x))
#ifndef max
#define max(x, y) (((x) > (y)) ? (x) : (y))
#endif
#ifndef min
#define min(x, y) (((x) < (y)) ? (x) : (y))
#endif
#define __int64 int64_t

#undef O_BINARY
#define O_BINARY 0
#define stricmp strcasecmp
#define strcmpi strcasecmp

// a name without a folder is one of the game's own files (its settings, the
// saved games): those are in the folder the menu gave
int   next_open(const char *name, int flags, ...);
FILE *next_fopen(const char *name, const char *mode);
#define open  next_open
#define fopen next_fopen

#endif