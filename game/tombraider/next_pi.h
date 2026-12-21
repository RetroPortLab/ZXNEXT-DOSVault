// NEXTDOSVAULT: Tomb Raider's 3D maths on the Pi Zero (0.59), the Next's side.
// Included by openlara/gapi/sw.h inside namespace GAPI (COLOR_8), after
// drawTriangleN.  What goes to the Pi and what comes back: tr_pi.h.  As Fade
// to Black's (game/fadeblack/next_render.cpp, 0.53-0.54), whose ways with the
// pager this keeps: the draw calls go in batches (two, in turn); the Pi works
// one out while the Next writes the next and feeds the drawing unit the
// results of the one before.  "nopi=1": the Next does it all, as before.
//
// GPL-2.0 or later

    void drawTriangleN(const ScreenN *a, const ScreenN *b, const ScreenN *c, const uint8 *tex);

    int piState;                        // 0 not known yet, 1 the Pi does it, 2 not
    bool piRec;                         // a batch is being written
    uint32 piBuf;                       // (which of the two)
    uint32 *piCmd = (uint32 *)((uint8 *)NG_PAGED + GEO_CMD);
    int piPend = -1;                    // the batch the Pi is working on (its buffer), or none
    uint32 piPendN;
    uint32 piN, piSum;                  // the batch's words so far, and their sum
    uint32 piChunkIdx = 1500;           // a batch goes when it has this many indices ("pichunk="; 0.60: 1500)
    float piFlatW = 0.06f, piFlatL = 2.0f;   // (0.60) triangles drawn flat: tr_pi.h ("flatw=" percent, "flatl=" rows x 10)            // a batch goes when it has this many indices ("pichunk=")
    uint32 piQueued;
    bool piMatsOk, piLightsOk, piCtxOk;
    bool piPart = true;                 // (0.65) register 7 sends part of a page (pi_pager.v and pilink.c 0.65; older ones send it all)
    float piMats[16];
    uint32 piLightW[1 + TR_LIGHTS_MAX * 5], piLightN;
    uint32 piTris, piFalls, piLocalDips, piDips;   // (counts for the log)
    bool piReplaying;
    const uint32 *pumpR;                // the next result for the drawing unit (0: none)

    inline uint32 *piCmdOf(uint32 b) {
        return (uint32 *)((uint8 *)NG_PAGED + GEO_CMD + b * GEO_CMD_BUF);
    }

    // (a write to the Pi's memory can still be on its way to the pager when register 7 is
    // written: a read through the pager waits for every write before it: Fade to Black 0.53)
    inline void pgFence() {
        (void)*(volatile uint32 *)NG_UNCACHED(&piCmd[piN ? piN - 1 : 0]);
    }

    // (core 0.53-0.55: a page step shares the SRAM with the CPU's own accesses: waited for
    // with interrupts off; kept, as Fade to Black does)
    inline void pgCmd(uint32 v) {
        pgFence();
        while (NG_PG(0) & 4) ;
        if ((v >> 30) == 3) {
            NG_PG(7) = v;
            return;
        }
        uint32 ms;
        __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(ms));
        NG_PG(7) = v;
        while (NG_PG(0) & 4) ;
        __asm__ volatile("csrw mstatus, %0" :: "r"(ms));
    }

    inline uint32 pgRing(uint32 v) {
        pgCmd(3u << 30 | v);
        while (NG_PG(0) & 4) ;
        return (NG_PG(0) & NG_PG_FAILED) ? GEO_ANSWER_BAD : NG_PG(7) & 0xFFFF;
    }

    inline bool piPaged(const void *p, uint32 n) {
        const uint32 a = (uint32)p;
        return a >= (uint32)NG_PAGED && a + n <= (uint32)NG_PAGED + GEO_CMD;
    }

    bool piReady() {
        if (piState == 0) {
            piState = 2;
            if (!spReady) spStart();
            if (spTri && (NG_PG(0) & 0x1B) == 0x13 && !ng_arg("nopi", 0)) {
                if (pgRing(0) == GEO_HELLO) {
                    if (pgRing(3u << 22 | TR_ASK) == TR_HELLO) {
                        piState = 1;
                        const char *c = ng_arg("pichunk", 0);
                        if (c) piChunkIdx = clampN(atoi(c), 90, 30000);
                        if ((c = ng_arg("flatw", 0))) piFlatW = atoi(c) * 0.01f;
                        if ((c = ng_arg("flatl", 0))) piFlatL = atoi(c) * 0.1f;
                        ng_log("Tomb Raider: the Pi does the 3D maths");
                    } else {
                        ng_log("Tomb Raider: the Pi's program is too old for its 3D maths (pilink.bin 0.60 or later)");
                    }
                }
            }
        }
        return piState == 1;
    }

    inline void piPut(uint32 v) {
        piSum += v;
        piCmd[piN++] = v;
    }

    void piBegin() {
        piRec = true;
        piSum = 0;
        piN = 0;
        piQueued = 0;
        piMatsOk = piLightsOk = piCtxOk = false;
    }

    // the batch written: closed and its pages sent
    void piClose() {
        piRec = false;
        piPut(C_END);
        piPut(piSum);
        const uint32 cmdPages = (piN * 4 + 4095) >> 12;
        for (uint32 i = 0; i < cmdPages; ++i) {
            // (0.65) the last page: only its words in use, if the core and the Pi can
            const uint32 left = piN - i * 1024;
            const uint32 part = piPart && left < 1024 ? left << 14 : 0;
            pgCmd(1u << 30 | part | (((GEO_CMD + piBuf * GEO_CMD_BUF) >> 12) + i));
        }
    }

    // the Pi rung for it (op: 0 do it now, 1 start it): its answer; a batch not as
    // written there (a page not as sent) is sent once more
    uint32 piLaunch(uint32 op) {
        const uint32 v = op << 22 | piBuf << 21 | piN;
        uint32 ans = pgRing(v);
        if ((ans & GEO_ANSWER_BAD) && ((ans >> 12 & 7) == 4 || (ans >> 12 & 7) == 5) && !(NG_PG(0) & NG_PG_FAILED)) {
            static int resent;
            if (resent < 8) {
                char m[96];
                snprintf(m, sizeof(m), "Tomb Raider: batch sent again (answer %x, %u words)", (unsigned)ans, (unsigned)piN);
                ng_log(m);
            }
            ++resent;
            const uint32 cmdPages = (piN * 4 + 4095) >> 12;
            for (uint32 i = 0; i < cmdPages; ++i) {
                volatile uint32 *w = (volatile uint32 *)NG_UNCACHED(piCmd + i * 1024);
                *w = *w;
            }
            for (uint32 i = 0; i < cmdPages; ++i) {
                pgCmd(1u << 30 | (((GEO_CMD + piBuf * GEO_CMD_BUF) >> 12) + i));
            }
            ans = pgRing(v);
        }
        return ans;
    }

    // a refused batch: true (its polygons are missing from the picture; after 8 the Next does it all)
    bool piRefused(uint32 ans, uint32 n) {
        if (!(ans & GEO_ANSWER_BAD)) {
            return false;
        }
        static int fails;
        if (fails < 8) {
            char m[96];
            snprintf(m, sizeof(m), "Tomb Raider: the Pi didn't do the 3D maths: answer %x, %u words, pager %x",
                     (unsigned)ans, (unsigned)n, (unsigned)NG_PG(0));
            ng_log(m);
        }
        if (++fails >= 8 || (NG_PG(0) & NG_PG_FAILED)) {
            ng_log("Tomb Raider: the Next does the 3D maths");
            piState = 2;
        }
        return true;
    }

    void piSwap() {
        piBuf ^= 1;
        piCmd = piCmdOf(piBuf);
        piN = 0;
    }

    // batch b's results (ans: its answer) made ready for the drawing unit: false if none
    bool piReplayStart(uint32 b, uint32 ans, uint32 cmdN) {
        if (piRefused(ans, cmdN)) {
            return false;
        }
        const uint32 resAt = b ? GEO_RES1 : GEO_RES;
        for (uint32 i = 0; i < ans; ++i) {
            pgCmd(2u << 30 | ((resAt >> 12) + i));      // (the old copies let go)
        }
        while (NG_PG(0) & 4) ;
        ng_cache_flush();
        // checked first: a wrong one could send the drawing unit anywhere
        const uint32 *r = (const uint32 *)((uint8 *)NG_PAGED + resAt);
        const uint32 n = r[0];
        uint32 sum = 0;
        if (n + 2 <= ans * 1024) {
            for (uint32 i = 0; i < n; ++i) {
                sum += r[2 + i];
            }
        }
        if (n + 2 > ans * 1024 || sum != r[1] || n < 3 || r[2 + n - 3] != R_END) {
            static int bad;
            if (bad < 8) {
                char m[96];
                snprintf(m, sizeof(m), "Tomb Raider: the Pi's answer not as sent: %u pages, %u words, sum %x not %x",
                         (unsigned)ans, (unsigned)n, (unsigned)sum, (unsigned)r[1]);
                ng_log(m);
            }
            if (++bad >= 8) {
                ng_log("Tomb Raider: the Next does the 3D maths");
                piState = 2;
            }
            return false;
        }
        pumpR = r + 2;
        return true;
    }

    // the results to the drawing unit: all of them, or while the unit is free
    void piPump(bool all) {
        if (!pumpR || piReplaying) {
            return;
        }
        piReplaying = true;
        // (the CPU's triangles: as the Pi was told to draw them)
        const short4 clip = swClipRect;
        const bool dt = swDepthTest, dw = swDepthWrite;
        uint8 *const lm = swLightmap;
        swDepthTest = swDepthWrite = true;
        swLightmap = swLightmapShade;
        const uint32 *r = pumpR;
        for (bool more = true; more; ) {
            if (!all && (NG_SP(0) & 0x4000)) {
                break;                  // (back to the game: the unit has work)
            }
            const uint32 h = *r++;
            switch (h & 0xFF) {
            case R_BLOCK: {
                    const uint32 first = h >> 16, n = h >> 8 & 0xFF;
                    if (first == 0 || first + n > 34 || (first <= 29 && first + n > 28)) {
                        ng_log("Tomb Raider: the Pi's answer has a wrong register");
                        r = 0;
                        more = false;
                        break;
                    }
                    volatile uint32 *d = &NG_SP(first);
                    if (first <= 8 && first + n > 8) spCmap = r[8 - first];    // (the CPU's colour table, as it now is)
                    for (uint32 k = n; k; --k) {
                        *d++ = *r++;
                    }
                    spDirty = true;
                }
                break;
            case R_REGS: {
                    static const uint8 list[TR_REGS] = TR_REG_LIST;
                    const uint32 mask = h >> 8;
                    if (mask >> TR_REGS) {
                        ng_log("Tomb Raider: the Pi's answer has a wrong register");
                        r = 0;
                        more = false;
                        break;
                    }
                    for (int k = 0; k < TR_REGS; k++) {
                        if (mask >> k & 1) {
                            if (list[k] == 8) spCmap = *r;     // (the CPU's colour table, as it now is)
                            NG_SP(list[k]) = *r++;
                        }
                    }
                    spDirty = true;
                }
                break;
            case R_TRI: {
                    if (r[0] >= 0x400000u) {
                        r = 0;
                        more = false;
                        break;
                    }
                    ScreenN sc[3];
                    memcpy(sc, r + 3, sizeof(sc));
                    swClipRect.x = (int16)(r[1] & 0xFFFF);
                    swClipRect.z = (int16)(r[1] >> 16);
                    swClipRect.y = (int16)(r[2] & 0xFFFF);
                    swClipRect.w = (int16)(r[2] >> 16);
                    drawTriangleN(&sc[0], &sc[1], &sc[2], (const uint8 *)r[0]);
                    piFalls++;
                    r += 3 + 18;
                }
                break;
            case R_END:
                piTris += r[0];
                r = 0;
                more = false;
                break;
            default:
                {
                    static int bad;
                    if (bad < 8) {
                        bad++;
                        char m[96];
                        snprintf(m, sizeof(m), "Tomb Raider: the Pi's answer is not as written (%x, word %d)", (unsigned)h, (int)(r - 1 - pumpR));
                        ng_log(m);
                    }
                }
                r = 0;
                more = false;
                break;
            }
        }
        pumpR = r;
        swClipRect = clip;
        swDepthTest = dt;
        swDepthWrite = dw;
        swLightmap = lm;
        piReplaying = false;
    }

    inline uint32 piWaitRing() {
        return pgRing(2u << 22);
    }

    // the batch so far to the Pi; the one it did before to the unit while it works
    void piChunk() {
        piClose();
        const int prev = piPend;
        const uint32 prevN = piPendN;
        uint32 prevAns = 0;
        piPump(true);                   // (the one before that: its results' pages are written again now)
        if (prev >= 0) {
            prevAns = piWaitRing();
        }
        const uint32 ans = piLaunch(1);
        piPend = -1;
        if (ans == GEO_STARTED) {
            piPend = piBuf;
            piPendN = piN;
        } else {
            piRefused(GEO_ANSWER_BAD | ans, piN);
        }
        if (prev >= 0 && piReplayStart(prev, prevAns, prevN)) {
            piPump(false);
        }
        piSwap();
    }

    // all that was sent to the Pi, drawn (before the Next draws anything itself, or the picture is done)
    void piFinish() {
        if (piReplaying) {
            return;
        }
        if (piRec) {
            piChunk();
        }
        piPump(true);
        if (piPend >= 0) {
            const int b = piPend;
            piPend = -1;
            const uint32 ans = piWaitRing();
            if (piReplayStart(b, ans, piPendN)) {
                piPump(true);
            }
        }
    }

    // a draw call to the Pi: false if the Next is to draw it itself
    bool piDip(Mesh *mesh, const MeshRange &range, const mat4 &m, const uint8 *tex, bool colored) {
        const Vertex *vb = mesh->vBuffer + range.vStart;
        const Index *ib = mesh->iBuffer + range.iStart;
        const uint32 vN = mesh->vCount - range.vStart;
        if (mesh->dynamic || !piPaged(vb, vN * sizeof(Vertex)) || !piPaged(ib, range.iCount * sizeof(Index))) {
            return false;
        }
        if (!mesh->piSent) {
            // its pages to the Pi, if written here since (as it was loaded)
            mesh->piSent = true;
            const uint32 lo = (uint32)NG_PAGED;
            const uint32 v0 = (uint32)mesh->vBuffer, v1 = v0 + mesh->vCount * sizeof(Vertex);
            const uint32 i0 = (uint32)mesh->iBuffer, i1 = i0 + mesh->iCount * sizeof(Index);
            for (uint32 a = v0 & ~4095u; a < v1; a += 4096) pgCmd(1u << 30 | (a - lo) >> 12);
            for (uint32 a = i0 & ~4095u; a < i1; a += 4096) pgCmd(1u << 30 | (a - lo) >> 12);
        }
        if (spLightOf != swLightmap) spLightReady(swLightmap);
        spUnitReady();
        piDips++;
        // its lights, as words
        uint32 lw[1 + TR_LIGHTS_MAX * 5];
        const int nl = min(lightsCount, (int32)TR_LIGHTS_MAX);
        lw[0] = T_LIGHTS | (uint32)nl << 4 | (uint32)ambient << 8;
        for (int i = 0; i < nl; i++) {
            const LightSW &L = lightsRel[i];
            lw[1 + i * 5] = L.intensity;
            memcpy(&lw[2 + i * 5], &L.pos.x, 4);
            memcpy(&lw[3 + i * 5], &L.pos.y, 4);
            memcpy(&lw[4 + i * 5], &L.pos.z, 4);
            memcpy(&lw[5 + i * 5], &L.radius, 4);
        }
        const uint32 lwN = 1 + nl * 5;
        const float mf[16] = { m.e00, m.e01, m.e02, m.e03, m.e10, m.e11, m.e12, m.e13,
                               m.e20, m.e21, m.e22, m.e23, m.e30, m.e31, m.e32, m.e33 };
        for (uint32 from = 0; from < (uint32)range.iCount; ) {
            if (pumpR) {
                piPump(false);          // (the batch before: what the unit has room for)
            }
            if (!piRec) {
                piBegin();
            }
            if (!piCtxOk) {
                piPut(T_CTX);
                piPut((uint32)(uint16)swClipRect.x | (uint32)(uint16)swClipRect.z << 16);
                piPut((uint32)(uint16)swClipRect.y | (uint32)(uint16)swClipRect.w << 16);
                piPut((uint32)spLight);
                uint32 u;
                memcpy(&u, &piFlatW, 4);
                piPut(u);
                memcpy(&u, &piFlatL, 4);
                piPut(u);
                piCtxOk = true;
            }
            if (!piMatsOk || memcmp(piMats, mf, sizeof(mf))) {
                piPut(T_MATS);
                for (int k = 0; k < 16; k++) {
                    uint32 u;
                    memcpy(&u, &mf[k], 4);
                    piPut(u);
                }
                memcpy(piMats, mf, sizeof(mf));
                piMatsOk = true;
            }
            if (!piLightsOk || piLightN != lwN || memcmp(piLightW, lw, lwN * 4)) {
                for (uint32 k = 0; k < lwN; k++) piPut(lw[k]);
                memcpy(piLightW, lw, lwN * 4);
                piLightN = lwN;
                piLightsOk = true;
            }
            const uint32 room = piChunkIdx > piQueued ? piChunkIdx - piQueued : 3;
            const uint32 to = min(from + max(room, (uint32)90), (uint32)range.iCount);
            piPut(T_DIP | (colored ? 1u << 4 : 0));
            piPut((uint32)vb);
            piPut(vN);
            piPut((uint32)ib);
            piPut(range.iCount);
            piPut((uint32)tex);
            piPut(from);
            piPut(to);
            piQueued += to - from;
            from = to;
            if (piQueued >= piChunkIdx || piN > GEO_CMD_MAX - 256) {
                piChunk();
            }
        }
        return true;
    }

    // the clip changed: for the draw calls from now
    void piClip() {
        piCtxOk = false;
    }
