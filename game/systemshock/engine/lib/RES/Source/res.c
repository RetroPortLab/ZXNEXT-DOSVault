/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

*/
//		Res.C		Resource Manager primary access routines
//		Rex E. Bradford (REX)
//
//		See the doc RESOURCE.DOC for information.
/*
 * $Header: r:/prj/lib/src/res/rcs/res.c 1.24 1994/07/15 18:19:33 xemu Exp $
 * $Log: res.c $
 * Revision 1.24  1994/07/15  18:19:33  xemu
 * added ResShrinkResDescTable
 *
 * Revision 1.23  1994/05/26  13:51:55  rex
 * Added ResInstallPager(ResDefaultPager) to ResInit()
 *
 * Revision 1.22  1994/02/17  11:24:51  rex
 * Moved most funcs out into other .c files
 *
 */

//#include <io.h>
//#include <stdlib.h>
#include <string.h>

#include <lg.h>
#include "lzw.h"
#include "res.h"
#include "res_.h"
//#include <memall.h>
//#include <_res.h>

//	The resource descriptor table

static ResPage resNone;        // of the ids no resource has
ResPage *gResPage[1024];
Id resDescMax;                 // max id in res desc
uint32_t resClock;

//	Some variables
/*
ResStat resStat;						// stats held
here static bool resPushedAllocators;	// did we push our allocators?
*/

//	---------------------------------------------------------
//		INITIALIZATION AND TERMINATION
//	---------------------------------------------------------
//
//	ResInit() initializes resource manager.

void ResInit() {
    int32_t i;

    // We must exit cleanly
    atexit(ResTerm);

    // init LZW system
    LzwInit();

    // Allocate initial resource descriptor table, default size (can't fail)
    TRACE("%s: RES system initialization", __FUNCTION__);

    resDescMax = ID_MIN;
    for (i = 0; i < 1024; i++) gResPage[i] = &resNone;

    // Clear file descriptor array

    for (i = 0; i <= MAX_RESFILENUM; i++)
        resFile[i].fd = NULL;

    // Add directory pointed to by RES env var to search path

    /*
    p = getenv("RES");
    if (p)
            ResAddPath(p);
    */

    TRACE("%s: RES system initialized", __FUNCTION__);

    // Install default pager
    // ResInstallPager(ResDefaultPager);
}

//	---------------------------------------------------------
//
//	ResTerm() terminates resource manager.

void ResTerm() {
    int32_t i;
    // Close all open resource files
    for (i = 0; i <= MAX_RESFILENUM; i++) {
        if (resFile[i].fd >= 0)
            ResCloseFile(i);
    }

    // We're outta here
    TRACE("%s: RES system terminated", __FUNCTION__);
}

//	---------------------------------------------------------
//
//	ResGrowResDescTable() grows resource descriptor table to
//	handle a new id.
//
//	This routine is normally called internally, but a client
//	program may call it directly too.
//
//		id = id

void ResGrowResDescTable(Id id) {
    ResPage **pp = &gResPage[id >> 6];
    if (*pp == &resNone) {
        ResPage *p = calloc(1, sizeof(ResPage));
        if (p == NULL) {
            ERROR("%s: no memory for descriptors", __FUNCTION__);
            return;
        }
        *pp = p;
    }
    if ((id | 63) > resDescMax) resDescMax = id | 63;
}

// NEXTDOSVAULT: when there is no memory left, the pager of the DOS game is
// needed after all: what isn't locked, and can be read again from its file,
// goes, the longest unused first.
int ResMakeRoom(uint32_t size) {
    uint32_t freed = 0;
    while (freed < size) {
        ResDesc *best = NULL;
        Id bestId = 0;
        for (int p = 0; p <= resDescMax >> 6; p++) {
            if (gResPage[p] == &resNone) continue;
            for (int i = 0; i < 64; i++) {
                ResDesc *d = &gResPage[p]->d[i];
                if (d->ptr == NULL || d->lock || d->offset <= RES_OFFSET_PENDING || d->filenum > MAX_RESFILENUM) continue;
                if (resFile[d->filenum].fd == NULL || resFile[d->filenum].pedit != NULL) continue;
                // (its pointer may be in use still: ResGet's is good until the next allocation or two)
                if (resClock - d->used < 6) continue;
                if (best == NULL || d->used < best->used) best = d, bestId = p * 64 + i;
            }
        }
        if (best == NULL) break;
        freed += best->fsize;
        ResDrop(bestId);
    }
    return freed != 0;
}
