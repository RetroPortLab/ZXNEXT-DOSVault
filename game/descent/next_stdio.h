// NEXTDOSVAULT: the engine's files are ours, not the C library's (next_files.cpp):
// this comes before every source (flags.txt: -include).
// GPL-3.0 or later, with leave to be linked with the engine
#if defined(__cplusplus) && !defined(NEXT_STDIO_H)
#define NEXT_STDIO_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
FILE *next_fopen(const char *name, const char *mode);
int next_fclose(FILE *f);
size_t next_fread(void *to, size_t one, size_t count, FILE *f);
size_t next_fwrite(const void *from, size_t one, size_t count, FILE *f);
int next_fseek(FILE *f, long at, int from);
long next_ftell(FILE *f);
int next_feof(FILE *f);
int next_fgetc(FILE *f);
int next_ungetc(int c, FILE *f);
char *next_fgets(char *to, int n, FILE *f);
int next_fputc(int c, FILE *f);
int next_fputs(const char *s, FILE *f);
int next_fprintf(FILE *f, const char *format, ...);
int next_printf(const char *format, ...);
int next_fileno(FILE *f);
int next_open(const char *name);
int next_close(int no);
int next_filelength(int no);
int next_read(int no, void *to, unsigned n);
int next_lseek(int no, int at, int from);
int next_remove(const char *name);
int next_rename(const char *from, const char *to);
#undef feof
#undef ferror
#undef getc
#undef putc
#undef fileno
#define fopen next_fopen
#define fclose next_fclose
#define fread next_fread
#define fwrite next_fwrite
#define fseek next_fseek
#define ftell next_ftell
#define feof next_feof
#define ferror(f) 0
#define fflush(f) 0
#define fgetc next_fgetc
#define getc next_fgetc
#define ungetc next_ungetc
#define fgets next_fgets
#define fputc next_fputc
#define putc next_fputc
#define fputs next_fputs
#define fprintf next_fprintf
#define printf next_printf
#define fileno next_fileno
#define remove next_remove
#define rename next_rename
#define unlink next_remove
#define setbuf(f, b) ((void) 0)
#define mkdir(name, mode) 0
#define NEXT_READ_ONLY_FD
// ("in the Pi's memory": static arrays that are large and seldom used; next_main.cpp turns
// the pager on before anything of the game runs, and they start as zeros)
#define NEXT_IN_PI __attribute__((section(".paged,\"aw\",@nobits#")))
#endif
