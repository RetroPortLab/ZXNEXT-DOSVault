// NEXTDOSVAULT: what a program that only joins a game has no use for
// GPL-2.0 or later
#include <string.h>
#include "doomtype.h"
#include "i_glob.h"
#include "net_client.h"
#include "net_dedicated.h"
#include "net_io.h"
#include "net_loop.h"
#include "net_petname.h"
#include "net_query.h"
#include "net_server.h"
#include "ngame.h"

net_module_t net_loop_client_module, net_loop_server_module;
void NET_SV_Init(void) {}
void NET_SV_Run(void) {}
void NET_SV_Shutdown(void) {}
void NET_SV_AddModule(net_module_t *m) {}
void NET_SV_RegisterWithMaster(void) {}
void NET_DedicatedServer(void) {}
void NET_MasterQuery(void) {}
void NET_LANQuery(void) {}
void NET_QueryAddress(const char *a) {}
net_addr_t *NET_FindLANServer(void) { return NULL; }
void NET_RequestHolePunch(net_context_t *c, net_addr_t *a) {}

// the name is the menu's
char *NET_GetRandomPetName(void)
{
    const char *a = ng_arg("player", 0);
    return (char *) (a && *a ? a : "Player");
}

// and no folders to look through
glob_t *I_StartGlob(const char *dir, const char *glob, int flags) { return NULL; }
glob_t *I_StartMultiGlob(const char *dir, int flags, const char *glob, ...) { return NULL; }
void I_EndGlob(glob_t *g) {}
const char *I_NextGlob(glob_t *g) { return NULL; }
