#ifndef H_GAPI_SW
#define H_GAPI_SW

#include "core.h"

#define PROFILE_MARKER(title)
#define PROFILE_LABEL(id, name, label)
#define PROFILE_TIMING(time)

//#define DITHER_FILTER

#if defined(_OS_LINUX) || defined(_OS_TNS)
    #define COLOR_16
#endif

#if defined(_OS_NEXT)
    // NEXTDOSVAULT: 320 x 200 colour numbers; the palette is the Next's own
    // (next_main.cpp: nextPalette), the water's and the grey one put there in turn
    #define COLOR_8
    #define CONV_COLOR(r,g,b) 0
    extern void nextPalette(const uint8 *rgb);
    #include "../../../fadeblack/geo_pi.h"     // (0.59: the Pi's ring, its pages and answers)
    #include "../../tr_pi.h"                   // (Tomb Raider's 3D maths on the Pi)
#elif defined(COLOR_16)
    #if defined(_OS_LINUX) || defined(_OS_TNS)
        #define COLOR_FMT_565
        #define CONV_COLOR(r,g,b) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    #else
        #define COLOR_FMT_555
        #define CONV_COLOR(r,g,b) (((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3))
    #endif
#else 
    #define COLOR_FMT_888
    #define CONV_COLOR(r,g,b) ((r << 16) | (g << 8) | b)
#endif

#define SW_MAX_DIST  (20.0f * 1024.0f)
#define SW_FOG_START (12.0f * 1024.0f)

namespace GAPI {

    using namespace Core;

    typedef ::Vertex Vertex;

    #if defined(COLOR_8)
        typedef uint8 ColorSW;
    #elif defined(COLOR_16)
        typedef uint16 ColorSW;
    #else
        typedef uint32 ColorSW;
    #endif
    typedef uint16 DepthSW;

    uint8   *swLightmap;
    uint8   swLightmapNone[32 * 256];
    uint8   swLightmapShade[32 * 256];
    ColorSW *swPalette;
    ColorSW swPaletteColor[256];
    ColorSW swPaletteWater[256];
    ColorSW swPaletteGray[256];
    uint8   swGradient[256];
    Tile8   *curTile;

    uint8 ambient;
    int32 lightsCount;

    struct LightSW {
        uint32 intensity;
        vec3   pos;
        float  radius;
    } lights[MAX_LIGHTS], lightsRel[MAX_LIGHTS];

// Shader
    struct Shader {
        void init(Pass pass, int type, int *def, int defCount) {}
        void deinit() {}
        void bind() {}
        void setParam(UniformType uType, const vec4  &value, int count = 1) {}
        void setParam(UniformType uType, const mat4  &value, int count = 1) {}
    };

// Texture
    struct Texture {
        uint8      *memory;
        int        width, height, origWidth, origHeight;
        TexFormat  fmt;
        uint32     opt;

        Texture(int width, int height, int depth, uint32 opt) : memory(0), width(width), height(height), origWidth(width), origHeight(height), fmt(FMT_RGBA), opt(opt) {}

        void init(void *data) {
            ASSERT((opt & OPT_PROXY) == 0);

            opt &= ~(OPT_CUBEMAP | OPT_MIPMAPS);

            memory = new uint8[width * height * 4];
            if (data) {
                update(data);
            }
        }

        void deinit() {
            if (memory) {
                delete[] memory;
            }
        }

        void generateMipMap() {}

        void update(void *data) {
            memcpy(memory, data, width * height * 4);
        }

        void bind(int sampler) {
            Core::active.textures[sampler] = this;

            if (!this || (opt & OPT_PROXY)) return;
            ASSERT(memory);

            curTile = NULL;
        }

        void bindTileIndices(Tile8 *tile) {
            curTile = (Tile8*)tile;
        }

        void unbind(int sampler) {}

        void setFilterQuality(int value) {
            if (value > Settings::LOW)
                opt &= ~OPT_NEAREST;
            else
                opt |= OPT_NEAREST;
        }
    };

// Mesh
    struct Mesh {
        Index        *iBuffer;
        GAPI::Vertex *vBuffer;

        int          iCount;
        int          vCount;
        bool         dynamic;
    #ifdef COLOR_8
        bool         piSent;        // (0.59) its pages sent to the Pi since it was written
    #endif

        Mesh(bool dynamic) : iBuffer(NULL), vBuffer(NULL), dynamic(dynamic) {
    #ifdef COLOR_8
            piSent = false;
    #endif
        }

        void init(Index *indices, int iCount, ::Vertex *vertices, int vCount, int aCount) {
            this->iCount  = iCount;
            this->vCount  = vCount;

            iBuffer = new Index[iCount];
            vBuffer = new Vertex[vCount];

            update(indices, iCount, vertices, vCount);
        }

        void deinit() {
            delete[] iBuffer;
            delete[] vBuffer;
        }

        void update(Index *indices, int iCount, ::Vertex *vertices, int vCount) {
    #ifdef COLOR_8
            piSent = false;
    #endif
            if (indices) {
                memcpy(iBuffer, indices, iCount * sizeof(indices[0]));
            }

            if (vertices) {
                memcpy(vBuffer, vertices, vCount * sizeof(vertices[0]));
            }
        }

        void bind(const MeshRange &range) const {}

        void initNextRange(MeshRange &range, int &aIndex) const {
            range.aIndex = -1;
        }
    };


    int cullMode, blendMode;

    ColorSW *swColor;
#ifdef TR_DEBUG
    int dbgIn, dbgFar, dbgNear, dbgBack, dbgOff, dbgDrawn, dbgFrames;
#define DBG(x) x
#else
#define DBG(x)
#endif
#ifdef COLOR_8
    uint8 swRgbColor[768], swRgbWater[768], swRgbGray[768];
    uint16 swZ[320 * 200] __attribute__((aligned(32)));

    // the core's drawing unit (span engine, core 0.47): draws each 16-pixel run
    // with the depth test while the CPU works out the next.  What it reads (the
    // tile, the lightmap row) must be in the SRAM; the CPU waits for it (spSync)
    // before it draws or clears pixels itself.
    #define SPZ_CMAP   NG_SP(8)
    #define SPZ_MASK   NG_SP(9)
    #define SPZ_STRIDE NG_SP(10)
    #define SPZ_ZDEST  NG_SP(11)
    #define SPZ_Z      NG_SP(12)
    #define SPZ_ZSTEP  NG_SP(13)
    enum { SPZ_TEST = 1 << 17, SPZ_SEE = 1 << 18, SPZ_HAS = 0x800 };
    bool spOn, spReady, spDirty, spTri;
    uint32 spCmap;

    void spStart() {
        spReady = true;
        spOn = ng_span_there() && (NG_SP(0) & SPZ_HAS) && !ng_arg("nospan", 0);
        if (spOn) {
            NG_SP_WIDTH = 256;
            SPZ_MASK = 0xFF | (0xFF << 16);
            SPZ_STRIDE = 0;
            SPZ_CMAP = spCmap = 0;
        }
        spTri = spOn && (NG_SP(0) & 0x1000) && !ng_arg("notri", 0);
    }
    inline void spSync() {
        if (spDirty) {
            ng_span_finish();
            spDirty = false;
        }
    }
    inline bool spCan(const void *p, uint32 n) { return (uint32)p + n <= 0x400000u; }
    void piFinish();                // (0.59: next_pi.h)
    void piClip();
    inline void spSyncAll() {       // (what the Pi was given drawn too)
        piFinish();
        spSync();
    }

    // (0.55) the triangle unit (core 0.51 on): it walks a triangle's rows and
    // divides out u and v itself, so the CPU only works out the gradients.  Its
    // colour table for a run is FOGB + 2048 x its "fog" step (F's whole part,
    // 1 to 15; 0 is none): the lightmap's 32 rows go to steps 1.25 .. 14.75
    // (a run may start a little outside the triangle's light), each step's
    // table the row at its middle.
    #define SPT(n) NG_SP(n)
    uint8 spLight[16 * 2048] __attribute__((aligned(32)));
    const uint8 *spLightOf;           // the lightmap spLight holds
    const float kLightStep = 13.5f / 31.0f;
    uint32 spMiss, spHit, spMissFit, spNoUnit;   // (counts: the CPU drew for their light / values / the polygon's kind)
    void spLightReady(const uint8 *lmap) {
        spSyncAll();
        for (int f = 1; f < 16; f++) {
            const int r = clamp((int32)((f + 0.5f - 1.25f) / kLightStep + 0.5f), 0, 31);
            memcpy(spLight + f * 2048, lmap + r * 256, 256);
        }
        spLightOf = lmap;
    }

    bool   swDepthTest = true, swDepthWrite = true;
#endif
    DepthSW *swDepth;
    short4  swClipRect;

    struct VertexSW {
        int32 x, y, z, w;
        int32 u, v, l;

        inline VertexSW operator + (const VertexSW &p) const {
            VertexSW ret;
            ret.x = x + p.x;
            ret.y = y;
            ret.z = z + p.z;
            ret.w = w + p.w;
            ret.u = u + p.u;
            ret.v = v + p.v;
            ret.l = l + p.l;
            return ret;
        }

        inline VertexSW operator - (const VertexSW &p) const {
            VertexSW ret;
            ret.x = x - p.x;
            ret.y = y;
            ret.z = z - p.z;
            ret.w = w - p.w;
            ret.u = u - p.u;
            ret.v = v - p.v;
            ret.l = l - p.l;
            return ret;
        }

        inline VertexSW operator * (const int32 s) const {
            VertexSW ret;
            ret.x = x * s;
            ret.y = y;
            ret.z = z * s;
            ret.w = w * s;
            ret.u = u * s;
            ret.v = v * s;
            ret.l = l * s;
            return ret;
        }

        inline VertexSW operator / (const int32 s) const {
            VertexSW ret;
            ret.x = x / s;
            ret.y = y;
            ret.z = z / s;
            ret.w = w / s;
            ret.u = u / s;
            ret.v = v / s;
            ret.l = l / s;
            return ret;
        }
    };

    Array<VertexSW> swVertices;
    Array<Index>    swIndices;
    Array<int32>    swTriangles;
    Array<int32>    swQuads;

    void init() {
        LOG("Renderer : %s\n", "Software");
        LOG("Version  : %s\n", "0.1");
        swDepth = NULL;
    }

    void deinit() {
        delete[] swDepth;
        swVertices.clear();
        swIndices.clear();
        swTriangles.clear();
        swQuads.clear();
    }

    void resize() {
        delete[] swDepth;
        //swDepth = new DepthSW[Core::width * Core::height];
    }

    inline mat4::ProjRange getProjRange() {
        return mat4::PROJ_ZERO_POS;
    }

    mat4 ortho(float l, float r, float b, float t, float znear, float zfar) {
        mat4 m;
        m.ortho(getProjRange(), l, r, b, t, znear, zfar);
        return m;
    }

    mat4 perspective(float fov, float aspect, float znear, float zfar, float eye) {
        mat4 m;
        m.perspective(getProjRange(), fov, aspect, znear, zfar, eye);
        return m;
    }

    bool beginFrame() {
        return true;
    }

    void endFrame() {}

    void resetState() {}

    void bindTarget(Texture *texture, int face) {}

    void discardTarget(bool color, bool depth) {}

    void copyTarget(Texture *dst, int xOffset, int yOffset, int x, int y, int width, int height) {}

    void setVSync(bool enable) {}

    void waitVBlank() {}

    void clear(bool color, bool depth) {
    #ifdef COLOR_8
        spSyncAll();
    #endif
    #ifdef TR_DEBUG
        if (color && ++dbgFrames % 25 == 0) { LOG("polys %d far %d near %d back %d off %d drawn %d\n", dbgIn, dbgFar, dbgNear, dbgBack, dbgOff, dbgDrawn); }
        if (color) dbgIn = dbgFar = dbgNear = dbgBack = dbgOff = dbgDrawn = 0;
    #endif
        if (color) {
            memset(swColor, 0x00, Core::width * Core::height * sizeof(ColorSW));
        }

        if (depth) {
        #ifdef COLOR_8
            memset(swZ, 0, sizeof(swZ));
        #endif
        }
    }

    void setClearColor(const vec4 &color) {}

    void setViewport(const short4 &v) {}

    void setScissor(const short4 &s) {
        swClipRect.x = s.x;
        swClipRect.y = Core::active.viewport.w - (s.y + s.w);
        swClipRect.z = s.x + s.z;
        swClipRect.w = Core::active.viewport.w - s.y;
    #ifdef COLOR_8
        piClip();
    #endif
    }

    void setDepthTest(bool enable) {
    #ifdef COLOR_8
        swDepthTest = enable;
    #endif
    }

    void setDepthWrite(bool enable) {
    #ifdef COLOR_8
        swDepthWrite = enable;
    #endif
    }

    void setColorWrite(bool r, bool g, bool b, bool a) {}

    void setAlphaTest(bool enable) {}

    void setCullMode(int rsMask) {}

    void setBlendMode(int rsMask) {}

    void setViewProj(const mat4 &mView, const mat4 &mProj) {}

    void updateLights(vec4 *lightPos, vec4 *lightColor, int count) {
        ambient = clamp(int32(active.material.y * 255), 0, 255);

        lightsCount = 0;
        for (int i = 0; i < count; i++) {
            if (lightColor[i].w >= 1.0f) {
                continue;
            }
            LightSW &light = lights[lightsCount++];
            vec4 &c = lightColor[i];
            light.intensity = uint32(((c.x + c.y + c.z) / 3.0f) * 255.0f);
            light.pos    = lightPos[i].xyz();
            light.radius = lightColor[i].w;
        }
    }

    void setFog(const vec4 &params) {}

    bool checkBackface(const VertexSW *a, const VertexSW *b, const VertexSW *c) {
        return ((b->x - a->x) >> 16) * (c->y - a->y) -
               ((c->x - a->x) >> 16) * (b->y - a->y) <= 0;
    }

    inline void sortVertices(VertexSW *&t, VertexSW *&m, VertexSW *&b) {
        if (t->y > m->y) swap(t, m);
        if (t->y > b->y) swap(t, b);
        if (m->y > b->y) swap(m, b);
    }

    inline void sortVertices(VertexSW *&t, VertexSW *&m, VertexSW *&b, VertexSW *&o) {
        if (t->y > m->y) swap(t, m);
        if (o->y > b->y) swap(o, b);
        if (t->y > o->y) swap(t, o);
        if (m->y > b->y) swap(m, b);
        if (m->y > o->y) swap(m, o);
    }

    inline void step(VertexSW &v, const VertexSW &d) {
        //v.w += d.w;
        v.u += d.u;
        v.v += d.v;
        v.l += d.l;
    }

    inline void step(VertexSW &v, const VertexSW &d, int32 count) {
        //v.w += d.w * count;
        v.u += d.u * count;
        v.v += d.v * count;
        v.l += d.l * count;
    }

    // https://www.flipcode.com/archives/Texturing_As_In_Unreal.shtml
    const int uvDither[8] = {
        32768, 16384,           0, 49152,   // (xx yy) for (y & 1 == 0)
        49152,     0,       32768, 16384    // (xx yy) for (y & 1 == 1)
    };

    void drawLine(const VertexSW &L, const VertexSW &R, int32 y) {
        int32 x1 = L.x >> 16;
        int32 x2 = R.x >> 16;

        int32 f = x2 - x1;
        if (f == 0) return;

        VertexSW dS = (R - L) / f;
        VertexSW S  = L;

        if (x1 < swClipRect.x) {
            x1 = swClipRect.x - x1;
            S.z += dS.z * x1;
            step(S, dS, x1);
            x1 = swClipRect.x;
        }
        if (x2 > swClipRect.z) x2 = swClipRect.z;

        int32 i = y * Core::width;

    #ifdef DITHER_FILTER
        const int *dithY = uvDither + ((y & 1) * 4);
    #endif

        for (int x = i + x1; x < i + x2; x++) {
            S.z += dS.z;

            DepthSW z = DepthSW(uint32(S.z) >> 16);

            {//if (swDepth[x] >= z) {
            #ifdef DITHER_FILTER
                const int *dithX = dithY + (x & 1);

                uint32 u = uint32(S.u + dithX[0]) >> 16;
                uint32 v = uint32(S.v + dithX[2]) >> 16;
            #else
                uint32 u = uint32(S.u) >> 16;
                uint32 v = uint32(S.v) >> 16;
            #endif

                uint8 index = curTile->index[(v << 8) + u];

                if (index != 0) {
                    index = swLightmap[((S.l >> (16 + 3)) << 8) + index];

                    swColor[x] = swPalette[index];
                    //swDepth[x] = z;
                }
            }

            step(S, dS);
        }
    }

    void drawPart(const VertexSW &a, const VertexSW &b, const VertexSW &c, const VertexSW &d) {
        VertexSW L, R, dL, dR;
        int32 minY, maxY;

        int32 f = c.y - a.y;
        dL = (c - a) / f;
        dR = (d - b) / f;

        L = a;
        R = b;

        minY = a.y;
        maxY = c.y;

        if (maxY < swClipRect.y || minY >= swClipRect.w) return;

        if (minY < swClipRect.y) {
            minY = swClipRect.y - minY;
            L.x += dL.x * minY;
            L.z += dL.z * minY;
            R.x += dR.x * minY;
            R.z += dR.z * minY;
            step(L, dL, minY);
            step(R, dR, minY);
            minY = swClipRect.y;
        }

        if (maxY > swClipRect.w) maxY = swClipRect.w;

        for (int y = minY; y < maxY; y++) {
            drawLine(L, R, y);
            L.x += dL.x;
            L.z += dL.z;
            R.x += dR.x;
            R.z += dR.z;
            step(L, dL);
            step(R, dR);
        }
    }

    void drawTriangle(Index *indices) {
    /*
             t
            /\ <----- top triangle
         m /__\/ n
           \  /\
             \  \ <-- bottom triangle
               \ \
                 \\
                   \
                    b
    */
        VertexSW _n;
        VertexSW *t = swVertices.items + indices[0];
        VertexSW *m = swVertices.items + indices[1];
        VertexSW *b = swVertices.items + indices[2];
        VertexSW *n = &_n;

        if (checkBackface(t, m, b))
            return;

        int32 cx1 = swClipRect.x << 16;
        int32 cx2 = swClipRect.z << 16;

        if (t->x < cx1 && m->x < cx1 && b->x < cx1)
            return;

        if (t->x > cx2 && m->x > cx2 && b->x > cx2)
            return;

        sortVertices(t, m, b);

        if (b->y < swClipRect.y || t->y > swClipRect.w)
            return;

        *n = ((*b - *t) / (b->y - t->y) * (m->y - t->y)) + *t;
        n->y = m->y;

        if (m->x > n->x) {
            swap(m, n);
        }

        if (m->y != t->y) drawPart(*t, *t, *m, *n);
        if (m->y != b->y) drawPart(*m, *n, *b, *b);
    }

    void drawQuad(Index *indices) {
    /*
             t
            /\ <----- top triangle
         m /__\/ n
           \  /\
            \   \ <-- quad
           p \/__\ o
             /\  / 
               \/ <-- bottom triangle
               b
    */
        VertexSW _n;
        VertexSW _p;
        VertexSW *t = swVertices.items + indices[0];
        VertexSW *m = swVertices.items + indices[1];
        VertexSW *b = swVertices.items + indices[2];
        VertexSW *o = swVertices.items + indices[3];
        VertexSW *n = &_n;
        VertexSW *p = &_p;

        if (checkBackface(t, m, b))
            return;

        int32 cx1 = swClipRect.x << 16;
        int32 cx2 = swClipRect.z << 16;

        if (t->x < cx1 && m->x < cx1 && o->x < cx1 && b->x < cx1)
            return;

        if (t->x > cx2 && m->x > cx2 && o->x > cx2 && b->x > cx2)
            return;

        sortVertices(t, m, b, o);

        if (b->y < swClipRect.y || t->y > swClipRect.w)
            return;

        if (checkBackface(t, b, m) == checkBackface(t, b, o)) {

            VertexSW d = (*b - *t) / (b->y - t->y);

            *n = *t + d * (m->y - t->y);
            *p = *t + d * (o->y - t->y);

            n->y = m->y;
            p->y = o->y;

        } else {

            if (o->y != t->y) {
                *n = *t + ((*o - *t) / (o->y - t->y) * (m->y - t->y));
                n->y = m->y;
            }

            if (m->y != b->y) {
                *p = *b + ((*m - *b) / (m->y - b->y) * (o->y - b->y));
                p->y = o->y;
            }

        }

        if (o->y != t->y && m->x > n->x) swap(m, n);
        if (m->y != b->y && p->x > o->x) swap(p, o);

        if (t->y != m->y) drawPart(*t, *t, *m, *n);
        if (m->y != o->y) drawPart(*m, *n, *p, *o);
        if (o->y != b->y) drawPart(*p, *o, *b, *b);
    }

    void applyLighting(VertexSW &result, const Vertex &vertex, float depth) {
        vec3 coord  = vec3(float(vertex.coord.x), float(vertex.coord.y), float(vertex.coord.z));
        vec3 normal = vec3(float(vertex.normal.x), float(vertex.normal.y), float(vertex.normal.z)).normal();
        float lighting = 0.0f;
        for (int i = 0; i < lightsCount; i++) {
            LightSW &light = lightsRel[i];
            vec3 dir = (light.pos - coord) * light.radius;
            float att = dir.length2();
            float lum = normal.dot(dir / sqrtf(att));
            lighting += (max(0.0f, lum) * max(0.0f, 1.0f - att)) * light.intensity;
        }

        lighting += result.l;

        depth -= SW_FOG_START;
        if (depth > 0.0f) {
            lighting *= clamp(1.0f - depth / (SW_MAX_DIST - SW_FOG_START), 0.0f, 1.0f);
        }

        result.l = (255 - min(255, int32(lighting))) << 16;
    }

    bool transform(const Index *indices, const Vertex *vertices, int iStart, int iCount, int vStart) {
        swVertices.reset();
        swIndices.reset();
        swTriangles.reset();
        swQuads.reset();

        mat4 swMatrix;
        swMatrix.viewport(0.0f, (float)Core::height, (float)Core::width, -(float)Core::height, 0.0f, 1.0f);
        swMatrix = swMatrix * mViewProj * mModel;

        const bool colored = vertices[vStart + indices[iStart]].color.w == 142;
        int vIndex = 0;
        bool isTriangle = false;

        for (int i = 0; i < iCount; i++) {
            const Index  index   = indices[iStart + i];
            const Vertex &vertex = vertices[vStart + index];

            vIndex++;

            if (vIndex == 1) {
                isTriangle = vertex.normal.w == 1;
            } else {
                if (vIndex == 4) { // loader splits quads to two triangles with indices 012[02]3, we ignore [02] to make it quad again!
                    vIndex++;
                    i++;
                    continue;
                }
            }

            vec4 c;
            c = swMatrix * vec4(vertex.coord.x, vertex.coord.y, vertex.coord.z, 1.0f);

            if (c.w < 0.0f || c.w > SW_MAX_DIST) { // skip primitive
                if (isTriangle) {
                    i += 3 - vIndex;
                } else {
                    i += 6 - vIndex;
                }
                vIndex = 0;
                continue;
            }

            c.x /= c.w;
            c.y /= c.w;
            c.z /= c.w;
            c.x = clamp(c.x, -16384.0f, 16384.0f);
            c.y = clamp(c.y, -16384.0f, 16384.0f);

            VertexSW result;
            result.x = int32(c.x) << 16;
            result.y = int32(c.y);
            result.z = uint32(clamp(c.z, 0.0f, 1.0f) * 65535.0f) << 16;
            result.w = int32(c.w);

            if (colored) {
                result.u = vertex.color.x << 16;
                result.v = 0;
            } else {
                result.u = (vertex.texCoord.x << 16);// / result.w;
                result.v = (vertex.texCoord.y << 16);// / result.w;
            }
            result.w = result.w << 16;
            result.l = ((vertex.light.x * ambient) >> 8);

            applyLighting(result, vertex, c.w);

            swIndices.push(swVertices.push(result));

            if (isTriangle && vIndex == 3) {
                swTriangles.push(swIndices.length - 3);
                vIndex = 0;
            } else if (vIndex == 6) {
                swQuads.push(swIndices.length - 4);
                vIndex = 0;
            }
        }

        return colored;
    }

    void transformLights() {
        memcpy(lightsRel, lights, sizeof(LightSW) * lightsCount);

        mat4 mModelInv = mModel.inverseOrtho();
        for (int i = 0; i < lightsCount; i++) {
            lightsRel[i].pos = mModelInv * lights[i].pos;
        }
    }

#ifdef COLOR_8
    // NEXTDOSVAULT: the polygons drawn with a depth buffer (16 bits of 1/w a
    // pixel) and their textures with the perspective right (worked out every
    // 16 pixels), instead of in the order they come and affine.  As
    // game/fadeblack/next_render.cpp does it.
    struct CornerN {
        float x, y, w;              // clip space (x, y: the viewport's), w: the distance
        float u, v, l;              // texel, light row (0 .. 31)
    };

    struct ScreenN {
        float x, y, iw, uw, vw, l;
    };


    const float kNearW = 16.0f;
    const float kZScale = 16.0f * 65000.0f * 65536.0f;  // 1/w to the depth buffer, 16.16 (w >= 16: below 65536)
    const float kZUnit  = 16.0f * 65000.0f * 256.0f;    // the same, 24.8 (the triangle unit)

    int32 swRecip[17];
    uint32 swPixels;                // covered by triangles (the speed line, EXTEND + 3)
    void readyRecip() { if (!swRecip[1]) for (int i = 1; i <= 16; i++) swRecip[i] = 65536 / i; }
    inline int32 clampN(int32 v, int32 lo, int32 hi) { return v < lo ? lo : v > hi ? hi : v; }
    inline int32 ceilN(float f) { const int32 i = (int32)f; return (float)i < f ? i + 1 : i; }    // (ceilf, quicker)

    void drawTriangleN(const ScreenN *a, const ScreenN *b, const ScreenN *c, const uint8 *tex) {
        if (b->y < a->y) swap(a, b);
        if (c->y < a->y) swap(a, c);
        if (c->y < b->y) swap(b, c);
        const float det = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
        if (det == 0.0f || c->y - a->y < 1e-4f) return;
        const float idet = 1.0f / det;
    #define GRAD(f, dx, dy) \
        const float dx = ((b->f - a->f) * (c->y - a->y) - (c->f - a->f) * (b->y - a->y)) * idet; \
        const float dy = ((c->f - a->f) * (b->x - a->x) - (b->f - a->f) * (c->x - a->x)) * idet;
        GRAD(iw, diwdx, diwdy)
        GRAD(uw, duwdx, duwdy)
        GRAD(vw, dvwdx, dvwdy)
        GRAD(l, dldx, dldy)
    #undef GRAD
        const int32 W = Core::width;
        int32 y0 = clampN(ceilN(a->y - 0.5f), swClipRect.y, swClipRect.w);
        int32 y1 = clampN(ceilN(c->y - 0.5f), swClipRect.y, swClipRect.w);
        const float dxac = (c->x - a->x) / (c->y - a->y);
        const float dxab = (b->y - a->y) > 1e-4f ? (b->x - a->x) / (b->y - a->y) : 0.0f;
        const float dxbc = (c->y - b->y) > 1e-4f ? (c->x - b->x) / (c->y - b->y) : 0.0f;
        const bool longLeft = det > 0.0f;
        const int32 dz = (int32)(diwdx * kZScale);
        const int32 dl = (int32)(dldx * 65536.0f);
        const uint8 *lmap = swLightmap;
        readyRecip();
        if (!spReady) spStart();
        const bool eng = spOn && swDepthTest && swDepthWrite && spCan(tex, 65536) && spCan(lmap, 32 * 256);
        if (eng) {
            NG_SP_TEX = (uint32)tex;
            SPZ_ZSTEP = (uint32)dz;
        } else {
            spSync();
        }
        for (int32 y = y0; y < y1; y++) {
            const float yc = y + 0.5f;
            const float xl0 = a->x + (yc - a->y) * dxac;
            const float xs = yc < b->y ? a->x + (yc - a->y) * dxab : b->x + (yc - b->y) * dxbc;
            const float xl = longLeft ? xl0 : xs;
            const float xr = longLeft ? xs : xl0;
            int32 x0 = clampN(ceilN(xl - 0.5f), swClipRect.x, swClipRect.z);
            int32 x1 = clampN(ceilN(xr - 0.5f), swClipRect.x, swClipRect.z);
            if (x0 >= x1) continue;
            swPixels += x1 - x0;
            const float px = x0 + 0.5f - a->x, py = yc - a->y;
            float iw = a->iw + px * diwdx + py * diwdy;
            float uw = a->uw + px * duwdx + py * duwdy;
            float vw = a->vw + px * dvwdx + py * dvwdy;
            uint32 z = (uint32)min(iw * kZScale, 4294900000.0f);
            int32 l = (int32)((a->l + px * dldx + py * dldy) * 65536.0f);
            ColorSW *dst = swColor + y * W;
            uint16  *zp  = swZ + y * W;
            if (eng) {
                NG_SP_DEST = (uint32)(dst + x0);
                SPZ_ZDEST = (uint32)(zp + x0);
            }
            float w0 = 1.0f / iw;
            int32 u = clampN((int32)(uw * w0 * 65536.0f), 0, 255 << 16);
            int32 v = clampN((int32)(vw * w0 * 65536.0f), 0, 255 << 16);
            int32 x = x0;
            while (x < x1) {
                const int32 n = x1 - x < 16 ? x1 - x : 16;
                iw += diwdx * n;
                uw += duwdx * n;
                vw += dvwdx * n;
                const float w1 = 1.0f / iw;
                const int32 u1 = clampN((int32)(uw * w1 * 65536.0f), 0, 255 << 16);
                const int32 v1 = clampN((int32)(vw * w1 * 65536.0f), 0, 255 << 16);
                const int32 rn = swRecip[n];   // 65536 / n: no divides
                const int32 du = (int32)(((int64)(u1 - u) * rn) >> 16), dv = (int32)(((int64)(v1 - v) * rn) >> 16);
                // the light: one row of the lightmap for these 16 (from their middle)
                const uint8 *lrow = lmap + (clampN((l + dl * (n >> 1)) >> 16, 0, 31) << 8);
                l += dl * n;
                if (eng) {
                    if ((uint32)lrow != spCmap) {
                        SPZ_CMAP = spCmap = (uint32)lrow;
                    }
                    NG_SP_S = u;
                    NG_SP_T = v;
                    NG_SP_SSTEP = du;
                    NG_SP_TSTEP = dv;
                    SPZ_Z = z;
                    NG_SP_COUNT = n | SPZ_TEST | SPZ_SEE;
                    spDirty = true;
                    z += dz * n;
                    x += n;
                    u = u1;
                    v = v1;
                    continue;
                }
                ColorSW *d = dst + x;
                uint16  *zq = zp + x;
                ColorSW *de = d + n;
                x += n;
                if (swDepthTest && swDepthWrite) {
                    int32 uu = u, vv = v;
                    do {
                        const uint32 zv = z >> 16;
                        if (zv > *zq) {
                            const uint8 t = tex[((vv >> 8) & 0xFF00) | ((uint32)uu >> 16)];
                            if (t) { *zq = zv; *d = lrow[t]; }
                        }
                        d++; zq++; z += dz; uu += du; vv += dv;
                    } while (d < de);
                } else {
                    int32 uu = u, vv = v;
                    do {
                        const uint8 t = tex[((vv >> 8) & 0xFF00) | ((uint32)uu >> 16)];
                        const uint32 zv = z >> 16;
                        if (t && !(swDepthTest && zv <= *zq)) {
                            if (swDepthWrite) *zq = zv;
                            *d = lrow[t];
                        }
                        d++; zq++; z += dz; uu += du; vv += dv;
                    } while (d < de);
                }
                u = u1;
                v = v1;
            }
        }
    }

    // one triangle to the triangle unit: false if the CPU is to draw it
    bool drawTriangleU(const ScreenN *a, const ScreenN *b, const ScreenN *c, const uint8 *tex) {
        if (b->y < a->y) swap(a, b);
        if (c->y < a->y) swap(a, c);
        if (c->y < b->y) swap(b, c);
        const float det = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
        if (det == 0.0f || c->y - a->y < 1e-4f) return true;
        int32 y0 = clampN(ceilN(a->y - 0.5f), swClipRect.y, swClipRect.w);
        int32 y1 = clampN(ceilN(c->y - 0.5f), swClipRect.y, swClipRect.w);
        if (y0 >= y1) return true;
        // (the unit can't hold the light at the lightmap's ends as the CPU does)
        if (!(a->l >= 0.0f && b->l >= 0.0f && c->l >= 0.0f && a->l <= 31.0f && b->l <= 31.0f && c->l <= 31.0f)) {
            spMiss++;
            return false;
        }
        const float idet = 1.0f / det;
    #define GRAD(f, dx, dy) \
        const float dx = ((b->f - a->f) * (c->y - a->y) - (c->f - a->f) * (b->y - a->y)) * idet; \
        const float dy = ((c->f - a->f) * (b->x - a->x) - (b->f - a->f) * (c->x - a->x)) * idet;
        GRAD(iw, diwdx, diwdy)
        GRAD(uw, duwdx, duwdy)
        GRAD(vw, dvwdx, dvwdy)
        GRAD(l, dldx, dldy)
    #undef GRAD
        const float dxac = (c->x - a->x) / (c->y - a->y);
        const float dxab = (b->y - a->y) > 1e-4f ? (b->x - a->x) / (b->y - a->y) : 0.0f;
        const float dxbc = (c->y - b->y) > 1e-4f ? (c->x - b->x) / (c->y - b->y) : 0.0f;
        if (!(fabsf(dxac) < 30000.0f && fabsf(dxab) < 30000.0f && fabsf(dxbc) < 30000.0f)) { spMissFit++; return false; }
        // depth 24.8 (stepped a pixel as an integer: it must not drift far), u/w and v/w scaled
        // as it (u = S x 2^24 / Z), light 20.12
        const float zs = kZUnit, k = kZUnit * (1.0f / 256.0f), lim = 268435456.0f;
        const float zX = diwdx * zs;
        if (!(fabsf(zX) < 65536.0f)) { spMissFit++; return false; }
        const float su = max(fabsf(a->uw), max(fabsf(b->uw), fabsf(c->uw))) * k;
        const float sv = max(fabsf(a->vw), max(fabsf(b->vw), fabsf(c->vw))) * k;
        if (!(su < lim && sv < lim && fabsf(duwdx * k) * 640.0f < lim && fabsf(dvwdx * k) * 640.0f < lim
              && fabsf(duwdy * k) * 480.0f < lim && fabsf(dvwdy * k) * 480.0f < lim)) { spMissFit++; return false; }
        // runs of 16, 32 or 64 pixels: longer where 1/w changes little, shorter where the light steps
        const float adw = fabsf(diwdx);
        const float iwMin = min(a->iw, min(b->iw, c->iw));
        int ln = adw * (64 * 64) < iwMin ? 2 : adw * (32 * 64) < iwMin ? 1 : 0;
        const int32 fStep = (int32)(dldx * kLightStep * 4096.0f);
        const int32 af = fStep < 0 ? -fStep : fStep;
        while (ln > 0 && af * (16 << ln) >= 4096) ln--;
        if (spLightOf != swLightmap) spLightReady(swLightmap);
        const int32 cx0 = swClipRect.x, cx1 = swClipRect.z;
        SPT(1)  = (uint32)tex;
        SPT(2)  = 256;
        SPT(5)  = (uint32)(int32)(duwdx * k);
        SPT(6)  = (uint32)(int32)(dvwdx * k);
        SPT(27) = (uint32)cx0 | (uint32)cx1 << 16;
        SPT(22) = (uint32)(int32)zX;
        SPT(33) = (uint32)fStep;
        SPT(32) = (uint32)(int32)(dldy * kLightStep * 4096.0f);
        const uint32 go = 0x80000000u | 0x40000000u | 0x10000000u | 0x20000000u | (uint32)ln << 25;
        const int32 ymid = clampN(ceilN(b->y - 0.5f), y0, y1);
        const bool longLeft = det > 0.0f;
        const float fx = cx0 + 0.5f;
        for (int part = 0; part < 2; part++) {
            const int32 ys = part ? (ymid > y0 ? ymid : y0) : y0, ye = part ? y1 : ymid;
            if (ye <= ys) continue;
            const float yc = ys + 0.5f;
            if (part && ymid > y0) {
                // (the unit has stepped the long edge and the values down to here)
                SPT(longLeft ? 18 : 16) = (uint32)(int32)((b->x + (yc - b->y) * dxbc - 0.5f) * 65536.0f);
                SPT(longLeft ? 19 : 17) = (uint32)(int32)(dxbc * 65536.0f);
                SPT(30) = go | (uint32)(ye - ys) << 16 | (uint32)ys;
                continue;
            }
            const float xa = a->x + (yc - a->y) * dxac;
            const float xs = part ? b->x + (yc - b->y) * dxbc : a->x + (yc - a->y) * dxab;
            const float dxs = part ? dxbc : dxab;
            SPT(16) = (uint32)(int32)(((longLeft ? xa : xs) - 0.5f) * 65536.0f);
            SPT(17) = (uint32)(int32)((longLeft ? dxac : dxs) * 65536.0f);
            SPT(18) = (uint32)(int32)(((longLeft ? xs : xa) - 0.5f) * 65536.0f);
            SPT(19) = (uint32)(int32)((longLeft ? dxs : dxac) * 65536.0f);
            const float ox = fx - a->x, oy = yc - a->y;
            SPT(20) = (uint32)(int32)((a->iw + ox * diwdx + oy * diwdy) * zs);
            SPT(21) = (uint32)(int32)(diwdy * zs);
            SPT(23) = (uint32)(int32)((a->uw + ox * duwdx + oy * duwdy) * k);
            SPT(24) = (uint32)(int32)(duwdy * k);
            SPT(25) = (uint32)(int32)((a->vw + ox * dvwdx + oy * dvwdy) * k);
            SPT(26) = (uint32)(int32)(dvwdy * k);
            SPT(31) = (uint32)(int32)(((a->l + ox * dldx + oy * dldy) * kLightStep + 1.25f) * 4096.0f);
            SPT(30) = go | (uint32)(ye - ys) << 16 | (uint32)ys;
        }
        spDirty = true;
        spHit++;
        return true;
    }

    void spUnitReady() {
        static bool once;
        if (!once) {            // (the picture and its depths: 320 a row, from these)
            once = true;
            SPT(28) = (uint32)swColor;
            SPT(29) = (uint32)swZ;
            SPT(34) = 255 | 255 << 16;
            SPT(35) = (uint32)spLight;
        }
    }

    #include "../../next_pi.h"

    // a polygon (3 or 4 corners): cut where it passes the camera, onto the screen, as triangles
    bool swOrtho;                   // the picture's own flat things (w = 1): nothing to cut

    void drawPolyN(CornerN *in, int n, const uint8 *tex) {
        CornerN buf[8];
        CornerN *src = in;
        int count = n;
        bool cut = false;
        for (int i = 0; i < n && !swOrtho; i++) {
            if (in[i].w < kNearW) { cut = true; break; }
        }
        if (cut) {
            int m = 0;
            for (int i = 0; i < n; i++) {
                const CornerN &s = in[i], &e = in[(i + 1) % n];
                const bool sIn = s.w >= kNearW, eIn = e.w >= kNearW;
                if (sIn) buf[m++] = s;
                if (sIn != eIn) {
                    const float t = (kNearW - s.w) / (e.w - s.w);
                    CornerN &o = buf[m++];
                    o.x = s.x + (e.x - s.x) * t;
                    o.y = s.y + (e.y - s.y) * t;
                    o.w = kNearW;
                    o.u = s.u + (e.u - s.u) * t;
                    o.v = s.v + (e.v - s.v) * t;
                    o.l = s.l + (e.l - s.l) * t;
                }
            }
            if (m < 3) { DBG(dbgNear++); return; }
            src = buf;
            count = m;
        }
        ScreenN sc[8];
        for (int i = 0; i < count; i++) {
            const CornerN &c = src[i];
            const float iw = 1.0f / c.w;
            sc[i].x  = clamp(c.x * iw, -16384.0f, 16384.0f);
            sc[i].y  = clamp(c.y * iw, -16384.0f, 16384.0f);
            sc[i].iw = iw;
            sc[i].uw = c.u * iw;
            sc[i].vw = c.v * iw;
            sc[i].l  = c.l;
        }
        // the back of it (the screen's y goes down)
        float area = 0.0f;
        for (int i = 0; i < count; i++) {
            const ScreenN &p = sc[i], &q = sc[(i + 1) % count];
            area += p.x * q.y - q.x * p.y;
        }
    #ifdef TR_DEBUG
        { static int n; if (n < 40) { n++; LOG("poly %d: (%d,%d w%d) (%d,%d) (%d,%d) area %d\n", count, (int)sc[0].x, (int)sc[0].y, (int)src[0].w, (int)sc[1].x, (int)sc[1].y, (int)sc[2].x, (int)sc[2].y, (int)area); } }
    #endif
        if (area <= 0.0f) { DBG(dbgBack++); return; }   // (as sw.h's checkBackface)
        // all off one side of the screen
        {
            int left = 0, right = 0, top = 0, bottom = 0;
            for (int i = 0; i < count; i++) {
                left   += sc[i].x < swClipRect.x;
                right  += sc[i].x > swClipRect.z;
                top    += sc[i].y < swClipRect.y;
                bottom += sc[i].y > swClipRect.w;
            }
            if (left == count || right == count || top == count || bottom == count) { DBG(dbgOff++); return; }
            DBG(dbgDrawn++);
        }
        if (!spReady) spStart();
        const bool unit = spTri && !swOrtho && swDepthTest && swDepthWrite && swLightmap == swLightmapShade && spCan(tex, 65536);
        if (unit) spUnitReady();
        if (!unit) spNoUnit += count - 2;
        for (int i = 1; i + 1 < count; i++) {
            if (!(unit && drawTriangleU(&sc[0], &sc[i], &sc[i + 1], tex))) {
                drawTriangleN(&sc[0], &sc[i], &sc[i + 1], tex);
            }
        }
    }

    float lightOfN(const Vertex &vertex, float base, float depth) {
        float lighting = 0.0f;
        if (lightsCount) {
            vec3 coord  = vec3(float(vertex.coord.x), float(vertex.coord.y), float(vertex.coord.z));
            vec3 normal = vec3(float(vertex.normal.x), float(vertex.normal.y), float(vertex.normal.z)).normal();
            for (int i = 0; i < lightsCount; i++) {
                LightSW &light = lightsRel[i];
                vec3 dir = (light.pos - coord) * light.radius;
                float att = dir.length2();
                float lum = normal.dot(dir / sqrtf(att));
                lighting += (max(0.0f, lum) * max(0.0f, 1.0f - att)) * light.intensity;
            }
        }
        lighting += base;
        depth -= SW_FOG_START;
        if (depth > 0.0f) {
            lighting *= clamp(1.0f - depth / (SW_MAX_DIST - SW_FOG_START), 0.0f, 1.0f);
        }
        return (255.0f - min(255.0f, lighting)) * (1.0f / 8.0f);
    }

    // a picture of its own (RGBA: the title's, the films'), flat on the screen:
    // its colours to the palette's nearest (a table of 15-bit colours)
    uint8 swNearest[32768];
    bool  swNearestReady;

    void readyNearest() {
        const uint8 *pal = swRgbColor;
        for (int c = 0; c < 32768; c++) {
            const int r = (c >> 7 & 0xF8) | 4, g = (c >> 2 & 0xF8) | 4, b = (c << 3 & 0xF8) | 4;
            int best = 0, bestD = 1 << 30;
            for (int i = 1; i < 256; i++) {
                const int dr = r - pal[i * 3], dg = g - pal[i * 3 + 1], db = b - pal[i * 3 + 2];
                const int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (d < bestD) { bestD = d; best = i; }
            }
            swNearest[c] = best;
        }
        swNearestReady = true;
    }

    void drawPictureN(const Texture *t, const Index *indices, const Vertex *vertices, int iCount, const mat4 &m) {
        spSyncAll();
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        for (int i = 0; i < iCount; i++) {
            const Vertex &vx = vertices[indices[i]];
            const float cx = vx.coord.x, cy = vx.coord.y, cz = vx.coord.z;
            const float w = m.e30 * cx + m.e31 * cy + m.e32 * cz + m.e33;
            const float x = (m.e00 * cx + m.e01 * cy + m.e02 * cz + m.e03) / w;
            const float y = (m.e10 * cx + m.e11 * cy + m.e12 * cz + m.e13) / w;
            if (x <= x0 && y <= y0) { u0 = vx.texCoord.x; v0 = vx.texCoord.y; }
            if (x >= x1 && y >= y1) { u1 = vx.texCoord.x; v1 = vx.texCoord.y; }
            x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x); y1 = max(y1, y);
        }
    #ifdef TR_DEBUG
        { static int n; if (n < 10) { n++; LOG("box %d %d %d %d uv %d %d %d %d\n", (int)x0, (int)y0, (int)x1, (int)y1, (int)u0, (int)v0, (int)u1, (int)v1); } }
    #endif
        if (!swNearestReady) readyNearest();
        const int32 W = Core::width;
        const int32 sx0 = clampN((int32)x0, swClipRect.x, swClipRect.z), sx1 = clampN((int32)x1, swClipRect.x, swClipRect.z);
        const int32 sy0 = clampN((int32)y0, swClipRect.y, swClipRect.w), sy1 = clampN((int32)y1, swClipRect.y, swClipRect.w);
        if (sx0 >= sx1 || sy0 >= sy1 || x1 - x0 < 1.0f || y1 - y0 < 1.0f) return;
        // texture coordinates: 0 .. 32767 across the picture's width and height
        const float du = (u1 - u0) / 32767.0f * t->width / (x1 - x0);
        const float dv = (v1 - v0) / 32767.0f * t->height / (y1 - y0);
        const float ub = u0 / 32767.0f * t->width + (sx0 + 0.5f - x0) * du;
        const float vb = v0 / 32767.0f * t->height;
        const uint8 *mem = t->memory;
        for (int32 y = sy0; y < sy1; y++) {
            const int32 ty = clampN((int32)(vb + (y + 0.5f - y0) * dv), 0, t->height - 1);
            const uint8 *row = mem + ty * t->width * 4;
            ColorSW *dst = swColor + y * W;
            int32 u = (int32)(ub * 65536.0f);
            const int32 dU = (int32)(du * 65536.0f);
            for (int32 x = sx0; x < sx1; x++, u += dU) {
                const uint8 *p = row + clampN(u >> 16, 0, t->width - 1) * 4;
                dst[x] = swNearest[(p[0] >> 3 << 10) | (p[1] >> 3 << 5) | (p[2] >> 3)];
            }
        }
    }

    void DIP(Mesh *mesh, const MeshRange &range) {
    #ifdef TR_DEBUG
        { static int n; if (n < 30) { n++; LOG("DIP tile %p i%d+%d v%d\n", curTile, range.iStart, range.iCount, range.vStart); } }
    #endif
        if (curTile == NULL) {
            const Texture *t = Core::active.textures[0];
        #ifdef TR_DEBUG
            { static int n; if (n < 10) { n++; LOG("pic %p mem %p %dx%d opt %x\n", t, t ? t->memory : 0, t ? t->width : 0, t ? t->height : 0, t ? t->opt : 0); } }
        #endif
            if (t && t->memory && !(t->opt & OPT_PROXY)) {
                mat4 m;
                m.viewport(0.0f, (float)Core::height, (float)Core::width, -(float)Core::height, 0.0f, 1.0f);
                m = m * mViewProj;          // (the filter pass's: no model matrix)
                if (m.e30 == 0.0f && m.e31 == 0.0f && m.e32 == 0.0f) {
                    // (its first quad: the title's black frame around it is the cleared screen)
                    drawPictureN(t, mesh->iBuffer + range.iStart, mesh->vBuffer + range.vStart, min(range.iCount, 6), m);
                }
            }
            return;
        }

        transformLights();

        mat4 m;
        m.viewport(0.0f, (float)Core::height, (float)Core::width, -(float)Core::height, 0.0f, 1.0f);
        m = m * mViewProj * mModel;

        const Index  *indices  = mesh->iBuffer + range.iStart;
        const Vertex *vertices = mesh->vBuffer + range.vStart;
        const bool colored = vertices[indices[0]].color.w == 142;
        swOrtho = m.e30 == 0.0f && m.e31 == 0.0f && m.e32 == 0.0f;
        const uint8 *tex = colored ? swGradient : curTile->index;

        // (0.59) to the Pi, if it can take it; else drawn here, after all it was given
        if (piReady()) {
            if (spTri && !swOrtho && swDepthTest && swDepthWrite && swLightmap == swLightmapShade && spCan(tex, 65536)
                && piDip(mesh, range, m, tex, colored)) {
                return;
            }
            piLocalDips++;
            piFinish();
        }

        // (0.55, as Fade to Black) each corner worked out once for the mesh, not once for
        // each polygon it is in, and its light only for polygons facing us on the screen
        static struct VC { int32 key; float x, y, w, l; bool lit; } vc[512];
        static int32 vcGen;
        vcGen += 0x10000;
        if (vcGen == 0) {           // (wrapped: start again)
            memset(vc, 0, sizeof(vc));
            vcGen = 0x10000;
        }
        CornerN c[4];
        VC *e[4];
        int i = 0;
        while (i < range.iCount) {
            const bool isTriangle = vertices[indices[i]].normal.w == 1;
            const int n = isTriangle ? 3 : 4;
            bool skip = false, near = false;
            for (int k = 0; k < n; k++) {
                // a quad comes as two triangles, 012 and 023: its corners are 0 1 2 5
                const int idx = indices[i + (k == 3 ? 5 : k)];
                VC &v = vc[idx & 511];
                const Vertex &vertex = vertices[idx];
                if (v.key != (vcGen | idx)) {
                    const float x = vertex.coord.x, y = vertex.coord.y, z = vertex.coord.z;
                    v.key = vcGen | idx;
                    v.w = m.e30 * x + m.e31 * y + m.e32 * z + m.e33;
                    v.x = m.e00 * x + m.e01 * y + m.e02 * z + m.e03;
                    v.y = m.e10 * x + m.e11 * y + m.e12 * z + m.e13;
                    v.lit = false;
                }
                if (v.w > SW_MAX_DIST) { skip = true; break; }
                e[k] = &v;
                CornerN &o = c[k];
                o.x = v.x;
                o.y = v.y;
                o.w = v.w;
                near |= v.w < kNearW;
                if (colored) {
                    o.u = vertex.color.x;
                    o.v = 0.0f;
                } else {
                    o.u = vertex.texCoord.x;
                    o.v = vertex.texCoord.y;
                }
            }
            if (!skip && !near && !swOrtho) {
                // its back to us (as drawPolyN): no need of its light
                float area = 0.0f, px = c[n - 1].x / c[n - 1].w, py = c[n - 1].y / c[n - 1].w;
                for (int k = 0; k < n; k++) {
                    const float qx = c[k].x / c[k].w, qy = c[k].y / c[k].w;
                    area += px * qy - qx * py;
                    px = qx;
                    py = qy;
                }
                if (area <= 0.0f) {
                    i += isTriangle ? 3 : 6;
                    continue;
                }
            }
            if (!skip) {
                for (int k = 0; k < n; k++) {
                    VC &v = *e[k];
                    if (!v.lit) {
                        const Vertex &vertex = vertices[indices[i + (k == 3 ? 5 : k)]];
                        v.l = lightOfN(vertex, float((vertex.light.x * ambient) >> 8), v.w);
                        v.lit = true;
                    }
                    c[k].l = v.l;
                }
            }
            DBG(dbgIn++);
            if (!skip) {
                drawPolyN(c, n, tex);
            } DBG(else dbgFar++;)
            i += isTriangle ? 3 : 6;
        }
    }
#else
    void DIP(Mesh *mesh, const MeshRange &range) {
        if (curTile == NULL) {
            //uint32 *tex = (uint32*)Core::active.textures[0]->memory; // TODO
            return;
        }

        transformLights();

        bool colored = transform(mesh->iBuffer, mesh->vBuffer, range.iStart, range.iCount, range.vStart);

        Tile8 *oldTile = curTile;

        if (colored) {
            curTile = (Tile8*)swGradient;
        }

        for (int i = 0; i < swQuads.length; i++) {
            drawQuad(&swIndices[swQuads[i]]);
        }

        for (int i = 0; i < swTriangles.length; i++) {
            drawTriangle(&swIndices[swTriangles[i]]);
        }

        curTile = oldTile;
    }

#endif


    void initPalette(Color24 *palette, uint8 *lightmap) {
        for (uint32 i = 0; i < 256; i++) {
            const Color24 &p = palette[i];
        #ifdef COLOR_8
            swRgbColor[i * 3 + 0] = p.r;
            swRgbColor[i * 3 + 1] = p.g;
            swRgbColor[i * 3 + 2] = p.b;
            swRgbWater[i * 3 + 0] = (uint32(p.r) * 150) >> 8;
            swRgbWater[i * 3 + 1] = (uint32(p.g) * 230) >> 8;
            swRgbWater[i * 3 + 2] = (uint32(p.b) * 230) >> 8;
            swRgbGray[i * 3 + 0] = (i * 57) >> 8;
            swRgbGray[i * 3 + 1] = (i * 29) >> 8;
            swRgbGray[i * 3 + 2] = (i * 112) >> 8;
            swPaletteColor[i] = swPaletteWater[i] = swPaletteGray[i] = i;
            swGradient[i]     = i;
            continue;
        #endif
            swPaletteColor[i] = CONV_COLOR(p.r, p.g, p.b);
            swPaletteWater[i] = CONV_COLOR((uint32(p.r) * 150) >> 8, (uint32(p.g) * 230) >> 8, (uint32(p.b) * 230) >> 8);
            swPaletteGray[i]  = CONV_COLOR((i * 57) >> 8, (i * 29) >> 8, (i * 112) >> 8);
            swGradient[i]     = i;
        }

    #ifdef COLOR_8
        spSyncAll();
    #endif
        for (uint32 i = 0; i < 256 * 32; i++) {
            swLightmapNone[i]  = i % 256;
            swLightmapShade[i] = lightmap[i];
        }

        swLightmap = swLightmapShade;
        swPalette  = swPaletteColor;
    #ifdef COLOR_8
        spLightOf  = NULL;             // (0.57) a new level's lightmap: the unit's table is made again
        nextPalette(swRgbColor);
        swNearestReady = false;
    #endif
    }

    void setPalette(ColorSW *palette) {
    #ifdef COLOR_8
        if (palette != swPalette) {
            nextPalette(palette == swPaletteWater ? swRgbWater : palette == swPaletteGray ? swRgbGray : swRgbColor);
        }
    #endif
        swPalette = palette;
    }

    void setShading(bool enabled) {
        swLightmap = enabled ? swLightmapShade : swLightmapNone;
    }

    vec4 copyPixel(int x, int y) {
        return vec4(0.0f); // TODO: read from framebuffer
    }
}

#endif
