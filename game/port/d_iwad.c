// NEXTDOSVAULT: which game a data file is, by its name
// GPL-2.0 or later
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "d_iwad.h"
#include "i_system.h"
#include "m_argv.h"
#include "m_misc.h"

static const struct { const char *name; GameMission_t mission; } iwads[] = {
    { "doom.wad", doom }, { "doomu.wad", doom }, { "doom1.wad", doom }, { "freedoom1.wad", doom },
    { "doom2.wad", doom2 }, { "doom2f.wad", doom2 }, { "freedoom2.wad", doom2 }, { "freedm.wad", doom2 },
    { "tnt.wad", pack_tnt }, { "plutonia.wad", pack_plut }, { "chex.wad", pack_chex }, { "hacx.wad", pack_hacx },
    { "heretic.wad", heretic }, { "heretic1.wad", heretic }, { "blasphem.wad", heretic }, { "hexen.wad", hexen }, { "strife1.wad", strife } };

char *D_FindIWAD(int mask, GameMission_t *mission)
{
    int p = M_CheckParmWithArgs("-iwad", 1);
    *mission = none;
    if (!p) I_Error("No WAD file was chosen");
    for (int i = 0; i < (int) arrlen(iwads); i++)
        if (!strcasecmp(M_BaseName(myargv[p + 1]), iwads[i].name) && (mask >> iwads[i].mission & 1)) *mission = iwads[i].mission;
    return myargv[p + 1];
}
boolean D_IsIWADName(const char *name)
{
    for (int i = 0; i < (int) arrlen(iwads); i++) if (!strcasecmp(name, iwads[i].name)) return true;
    return false;
}
// other files a game wants (chex.deh): in its own folder
char *D_FindWADByName(const char *name)
{
    int p = M_CheckParmWithArgs("-iwad", 1);
    char *dir = M_DirName(p ? myargv[p + 1] : ""), *f = M_StringJoin(dir, "/", name, NULL);
    free(dir);
    if (M_FileExists(f)) return f;
    free(f);
    return NULL;
}
// (an add-on or a .deh on the command line has its whole path)
char *D_TryFindWADByName(const char *name) { return M_StringDuplicate(name); }
const char *D_SaveGameIWADName(GameMission_t mission, GameVariant_t variant) { return ""; }
const char *D_SuggestIWADName(GameMission_t mission, GameMode_t mode) { return "unknown.wad"; }
const char *D_SuggestGameName(GameMission_t mission, GameMode_t mode) { return "Unknown game"; }
void D_CheckCorrectIWAD(GameMission_t mission) {}
