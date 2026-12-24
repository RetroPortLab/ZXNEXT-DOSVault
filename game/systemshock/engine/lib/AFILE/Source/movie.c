/*

Copyright (C) 2018 Shockolate Project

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

#include "afile.h"
#include "res.h"
#include "res_.h"
#include <stdlib.h>
#include <string.h>

int32_t AfilePrepareRes(Id id, Afile *afile) {

    // NEXTDOSVAULT: read from its file as it plays; only a packed one is
    // brought into memory whole
    MFILE *mf = (MFILE *)calloc(1, sizeof(MFILE));

    if (ResFlags(id) & RDF_LZW) {
        uint8_t *ptr = ResLock(id);
        mf->size = ResSize(id);
        mf->p = (unsigned char *)malloc(mf->size);
        memcpy(mf->p, ptr, mf->size);
        ResUnlock(id);
        ResDrop(id);
    } else {
        ResDesc *prd = RESDESC(id);
        mf->fd = resFile[prd->filenum].fd;
        mf->base = prd->offset;
        mf->size = prd->fsize;
    }

    int32_t error = AfileOpen(afile, mf, AFILE_MOV);

    return error;
}
