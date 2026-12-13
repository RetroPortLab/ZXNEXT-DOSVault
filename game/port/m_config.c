// NEXTDOSVAULT: the settings file, "name value" lines (Chocolate Doom's m_config.c
// in small: the same names; keys are Doom's own key numbers)
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "m_config.h"
#include "m_misc.h"
#include "ngame.h"

typedef struct { const char *name; void *at; char type; } var_t;
static var_t vars[224];
static int vars_n;
const char *configdir = "";
static char path[64];

static void bind(const char *name, void *at, char type)
{
    if (vars_n < (int) arrlen(vars)) vars[vars_n++] = (var_t) { M_StringDuplicate(name), at, type };
}
void M_BindIntVariable(const char *name, int *v) { bind(name, v, 'i'); }
void M_BindFloatVariable(const char *name, float *v) {}
void M_BindStringVariable(const char *name, char **v) { bind(name, v, 's'); }

static var_t *find(const char *name)
{
    for (int i = 0; i < vars_n; i++) if (!strcmp(vars[i].name, name)) return &vars[i];
    return NULL;
}
boolean M_SetVariable(const char *name, const char *value)
{
    var_t *v = find(name);
    if (!v) return false;
    if (v->type == 'i') *(int *) v->at = strtol(value, NULL, 0);
    else *(char **) v->at = M_StringDuplicate(value);
    return true;
}
int M_GetIntVariable(const char *name) { var_t *v = find(name); return v && v->type == 'i' ? *(int *) v->at : 0; }
const char *M_GetStringVariable(const char *name) { var_t *v = find(name); return v && v->type == 's' ? *(char **) v->at : NULL; }
float M_GetFloatVariable(const char *name) { return 0; }

void M_SetConfigDir(const char *dir) {}
void M_SetMusicPackDir(void) {}
void M_SetConfigFilenames(const char *main_config, const char *extra)
{
    const char *d = ng_arg("dir", 0);
    M_snprintf(path, sizeof(path), "%s/%s", d ? d : "", extra);
}

void M_SaveDefaults(void);
// a number that changes with any of the settings
static uint32_t vars_sum(void)
{
    uint32_t h = 1;
    for (int i = 0; i < vars_n; i++) h = h * 31 + (vars[i].type == 'i' ? *(uint32_t *) vars[i].at : 0);
    return h;
}
static uint32_t saved_sum;
// (the player may leave by the NEXTDOSVAULT menu, which the game doesn't see, so
// the settings are saved as the game's own menu closes)
void port_save_settings(void) { if (vars_sum() != saved_sum) M_SaveDefaults(); }

void M_LoadDefaults(void)
{
    FILE *f = fopen(path, "r");
    char line[128];
    saved_sum = vars_sum();
    if (!f) return;
    while (fgets(line, sizeof(line), f))
    {
        char *v = strpbrk(line, " \t"), *e;
        if (!v) continue;
        *v++ = 0;
        while (*v == ' ' || *v == '\t') v++;
        e = v + strlen(v);
        while (e > v && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        if (*v == '"' && e > v + 1 && e[-1] == '"') { e[-1] = 0; v++; }
        M_SetVariable(line, v);
    }
    fclose(f);
    saved_sum = vars_sum();
}

void M_SaveDefaults(void)
{
    FILE *f = path[0] ? fopen(path, "w") : NULL;
    if (!f) return;
    saved_sum = vars_sum();
    for (int i = 0; i < vars_n; i++)
        if (vars[i].type == 'i') fprintf(f, "%-30s %d\n", vars[i].name, *(int *) vars[i].at);
        else fprintf(f, "%-30s \"%s\"\n", vars[i].name, *(char **) vars[i].at ? *(char **) vars[i].at : "");
    fclose(f);
}
void M_SaveDefaultsAlternate(const char *main, const char *extra) { M_SaveDefaults(); }

// (the menu made the folder, one for each data file)
char *M_GetSaveGameDir(const char *iwadname)
{
    const char *s = ng_arg("saves", 0);
    return s ? M_StringJoin(s, "/", NULL) : M_StringDuplicate("");
}
char *M_GetAutoloadDir(const char *iwadname) { return NULL; }
