// NEXTDOSVAULT: one player, no network
// GPL-2.0 or later
#include <string.h>
#include "doomtype.h"
#include "net_client.h"
#include "net_dedicated.h"
#include "net_gui.h"
#include "net_io.h"
#include "net_loop.h"
#include "net_query.h"
#include "net_sdl.h"
#include "net_server.h"
#include "w_checksum.h"

boolean net_client_connected, net_client_received_wait_data, net_waiting_for_launch, drone;
net_waitdata_t net_client_wait_data;
char *net_client_reject_reason = "", *net_player_name = "Player";
net_module_t net_sdl_module, net_loop_client_module, net_loop_server_module;
void NET_Init(void) {}
void NET_BindVariables(void) {}
boolean NET_CL_Connect(net_addr_t *a, net_connect_data_t *d) { return false; }
void NET_CL_Disconnect(void) {}
void NET_CL_Run(void) {}
void NET_CL_StartGame(net_gamesettings_t *s) {}
void NET_CL_SendTiccmd(ticcmd_t *t, int maketic) {}
boolean NET_CL_GetSettings(net_gamesettings_t *s) { return false; }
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
void NET_WaitForLaunch(void) {}
char *NET_AddrToString(net_addr_t *a) { return ""; }
void NET_ReferenceAddress(net_addr_t *a) {}
void NET_ReleaseAddress(net_addr_t *a) {}
void W_Checksum(sha1_digest_t d) { memset(d, 0, sizeof(sha1_digest_t)); }

// and no folders to look through
#include "i_glob.h"
glob_t *I_StartGlob(const char *dir, const char *glob, int flags) { return NULL; }
glob_t *I_StartMultiGlob(const char *dir, int flags, const char *glob, ...) { return NULL; }
void I_EndGlob(glob_t *g) {}
const char *I_NextGlob(glob_t *g) { return NULL; }
