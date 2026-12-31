// NEXTDOSVAULT: the card's files for the game's file class (next_main.cpp).
// Its FILE is ours, not the C library's.  GPL-3.0 or later
#ifndef NEXT_FILE_H
#define NEXT_FILE_H
#include <stdio.h>
FILE *next_fopen(const char *name, const char *mode);   // (asks the card only for names that can be there)
int next_fclose(FILE *f);
size_t next_fread(void *to, size_t one, size_t count, FILE *f);
size_t next_fwrite(const void *from, size_t one, size_t count, FILE *f);
int next_fseek(FILE *f, long at, int from);
long next_ftell(FILE *f);
int next_feof(FILE *f);
#undef feof
#undef ferror
#undef clearerr
#define fclose next_fclose
#define fread next_fread
#define fwrite next_fwrite
#define fseek next_fseek
#define ftell next_ftell
#define feof next_feof
#define ferror(f) 0
#define clearerr(f) ((void) 0)
#define fflush(f) 0
#endif
