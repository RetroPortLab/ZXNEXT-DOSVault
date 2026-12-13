// NEXTDOSVAULT: WAD files, read straight from the card into the buffer
// GPL-2.0 or later
#include "w_file.h"
#include "z_zone.h"
#include "m_misc.h"
#include "ngame.h"

typedef struct { wad_file_t wad; int h; } next_wad_file_t;
extern wad_file_class_t next_wad_file;

static wad_file_t *Next_OpenFile(const char *path)
{
    int h = ng_open(path, NG_RD);
    next_wad_file_t *f;
    if (h < 0) return NULL;
    f = Z_Malloc(sizeof(*f), PU_STATIC, 0);
    f->wad.file_class = &next_wad_file;
    f->wad.mapped = NULL;
    f->wad.length = ng_size(h);
    f->wad.path = M_StringDuplicate(path);
    f->h = h;
    return &f->wad;
}

static void Next_CloseFile(wad_file_t *wad)
{
    ng_close(((next_wad_file_t *) wad)->h);
    Z_Free(wad);
}

static size_t Next_Read(wad_file_t *wad, unsigned int offset, void *buffer, size_t len)
{
    int n;
    // (a card that fails once often reads well the next time)
    for (int i = 0; i < 3; i++)
        if ((n = ng_read(((next_wad_file_t *) wad)->h, offset, buffer, len)) >= 0) return n;
    return 0;
}

wad_file_class_t next_wad_file = { Next_OpenFile, Next_CloseFile, Next_Read };

wad_file_t *W_OpenFile(const char *path) { return next_wad_file.OpenFile(path); }
void W_CloseFile(wad_file_t *wad) { wad->file_class->CloseFile(wad); }
size_t W_Read(wad_file_t *wad, unsigned int offset, void *buffer, size_t len) { return wad->file_class->Read(wad, offset, buffer, len); }
