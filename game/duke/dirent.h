// NEXTDOSVAULT: no folder can be listed by a game
#ifndef NEXT_DIRENT_H
#define NEXT_DIRENT_H
struct dirent { char d_name[16]; };
typedef struct DIR DIR;
static inline DIR *opendir(const char *n) { return 0; }
static inline struct dirent *readdir(DIR *d) { return 0; }
static inline int closedir(DIR *d) { return 0; }
#endif