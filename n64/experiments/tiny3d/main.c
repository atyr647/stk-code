// Draw one captured STK race frame with libdragon's OpenGL (T3D=0, what the
// port does now) or with Tiny3D (T3D=1), and time it.
#include <libdragon.h>
#include <GL/gl.h>
#include <GL/gl_integration.h>
#include <t3d/t3d.h>
#include <t3d/t3dmath.h>
#include <math.h>

#define ALIGN16(x) (((x) + 15) & ~15)
#define F_TEX 1
#define F_LIT 2
#define F_CULL 8
#define F_ZBUF 64
#define F_ZWRITE 256
#define IS_BLEND(type) ((type) == 14 || (type) == 23)

typedef struct { float pos[3], normal[3]; uint8_t rgba[4]; float uv[2]; } Vertex;
typedef struct { uint16_t wrap_s, wrap_t; sprite_t *spr; GLuint gl; } Texture;
typedef struct { uint32_t first, nv; uint32_t tri0, ntri; } Chunk;
typedef struct {
    int tex; uint32_t flags, type, nv, ni;
    const float *world, *view, *proj;
    const Vertex *v; const uint16_t *idx;
    // Tiny3D
    T3DMat4FP *model; T3DVertPacked *packed; Chunk *chunks; int nchunks;
    uint8_t *local;
} Draw;

static Texture tex[256];
static Draw draw[256];
static int ntex, ndraw;
static float ambient[3];
static int tris_total, verts_loaded, uv_clamped, uv_wide;

static void load(void)
{
    int size;
    uint8_t *d = asset_load("rom:/frame.bin", &size);
    ntex = *(uint32_t *)(d + 4);
    ndraw = *(uint32_t *)(d + 8);
    memcpy(ambient, d + 12, 12);
    uint32_t o = ALIGN16(24);
    for (int i = 0; i < ntex; i++) {
        uint32_t len = *(uint32_t *)(d + o);
        tex[i].wrap_s = *(uint16_t *)(d + o + 4);
        tex[i].wrap_t = *(uint16_t *)(d + o + 6);
        o = ALIGN16(o + 8);
        tex[i].spr = malloc_uncached(len);
        memcpy(tex[i].spr, d + o, len);
        o = ALIGN16(o + len);
    }
    for (int i = 0; i < ndraw; i++) {
        Draw *w = &draw[i];
        const uint32_t *h = (const uint32_t *)(d + o);
        w->tex = h[0]; w->flags = h[1]; w->type = h[2]; w->nv = h[3]; w->ni = h[4];
        o = ALIGN16(o + 20);
        w->world = (const float *)(d + o);
        w->view = w->world + 16; w->proj = w->world + 32;
        o = ALIGN16(o + 192);
        w->v = (const Vertex *)(d + o);
        o = ALIGN16(o + w->nv * 36);
        w->idx = (const uint16_t *)(d + o);
        o = ALIGN16(o + w->ni * 2);
        tris_total += w->ni / 3;
    }
    data_cache_hit_writeback_invalidate(d, size);
}

static void repeats(rdpq_texparms_t *p, const Texture *t)
{
    memset(p, 0, sizeof(*p));
    p->s.repeats = t->wrap_s ? 1 : REPEAT_INFINITE;
    p->t.repeats = t->wrap_t ? 1 : REPEAT_INFINITE;
}

#if !T3D
/* ---------------------------------------------------------------- OpenGL */
static void setup(void)
{
    gl_init();
    for (int i = 0; i < ntex; i++) {
        rdpq_texparms_t p; repeats(&p, &tex[i]);
        glGenTextures(1, &tex[i].gl);
        glBindTexture(GL_TEXTURE_2D, tex[i].gl);
        glSpriteTextureN64(GL_TEXTURE_2D, tex[i].spr, &p);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
}

static void render(void)
{
    gl_context_begin();
    glClearColor(0, 0, 0, 1);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
    glFrontFace(GL_CW);
    glCullFace(GL_BACK);
    glDepthFunc(GL_LEQUAL);
    const float white[4] = {1, 1, 1, 1}, amb[4] = {ambient[0], ambient[1], ambient[2], 1};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glColorMaterial(GL_FRONT_AND_BACK, GL_DIFFUSE);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, white);
    glEnable(GL_COLOR_MATERIAL);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (int i = 0; i < ndraw; i++) {
        const Draw *w = &draw[i];
        glMatrixMode(GL_PROJECTION); glLoadMatrixf(w->proj);
        glMatrixMode(GL_MODELVIEW); glLoadMatrixf(w->view); glMultMatrixf(w->world);
        if (w->flags & F_LIT) glEnable(GL_LIGHTING); else glDisable(GL_LIGHTING);
        if (w->flags & F_CULL) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
        if (w->flags & F_ZBUF) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask((w->flags & F_ZWRITE) ? GL_TRUE : GL_FALSE);
        if (IS_BLEND(w->type)) {
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0);
        } else { glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST); }
        if (w->tex >= 0) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, tex[w->tex].gl); }
        else glDisable(GL_TEXTURE_2D);
        glVertexPointer(3, GL_FLOAT, 36, w->v->pos);
        glNormalPointer(GL_FLOAT, 36, w->v->normal);
        glColorPointer(4, GL_UNSIGNED_BYTE, 36, w->v->rgba);
        glTexCoordPointer(2, GL_FLOAT, 36, w->v->uv);
        glDrawElements(GL_TRIANGLES, w->ni, GL_UNSIGNED_SHORT, w->idx);
    }
    gl_context_end();
}
#else
/* ---------------------------------------------------------------- Tiny3D */
static T3DViewport viewport;
static T3DMat4 view, proj;

static int16_t clamp16(float f)
{
    if (f > 32767 || f < -32768) uv_clamped++;
    return f > 32767 ? 32767 : f < -32768 ? -32768 : (int16_t)lroundf(f);
}

// Convert a draw once: chunks of at most 64 vertices with their own indices.
static void prepare(Draw *w)
{
    // positions relative to the mesh's centre: the RSP's matrices are fixed
    // point, and large coordinates lose precision in them
    float lo3[3] = {1e9f, 1e9f, 1e9f}, hi3[3] = {-1e9f, -1e9f, -1e9f}, mid[3];
    for (uint32_t i = 0; i < w->nv; i++)
        for (int k = 0; k < 3; k++) {
            lo3[k] = fminf(lo3[k], w->v[i].pos[k]);
            hi3[k] = fmaxf(hi3[k], w->v[i].pos[k]);
        }
    float big = 0.001f;
    for (int k = 0; k < 3; k++) {
        mid[k] = (lo3[k] + hi3[k]) / 2;
        big = fmaxf(big, (hi3[k] - lo3[k]) / 2);
    }
    float s = 1;
    while (s * 2 * big < 32000 && s < 64) s *= 2;     // 1/s keeps 10 bits
    while (s * big > 32000) s /= 2;

    T3DMat4 m;
    memcpy(&m, w->world, 64);
    for (int r = 0; r < 4; r++)
        m.m[3][r] += m.m[0][r] * mid[0] + m.m[1][r] * mid[1] + m.m[2][r] * mid[2];
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 4; r++) m.m[c][r] /= s;
    w->model = malloc_uncached(sizeof(T3DMat4FP));
    t3d_mat4_to_fixed(w->model, &m);

    const int ntri = w->ni / 3;
    int16_t *map = malloc(w->nv * 2);
    w->chunks = malloc(sizeof(Chunk) * (ntri + 2));
    w->local = malloc(w->ni);
    w->packed = malloc_uncached(sizeof(T3DVertPacked) * (w->ni / 2 + ntri + 2));
    uint32_t out = 0;          // in vertices, always even at a chunk start
    float tw = 0, th = 0;
    if (w->tex >= 0) { tw = tex[w->tex].spr->width; th = tex[w->tex].spr->height; }
    for (int t = 0; t < ntri; ) {
        Chunk *c = &w->chunks[w->nchunks++];
        c->first = out / 2; c->nv = 0; c->tri0 = t; c->ntri = 0;
        memset(map, 0xFF, w->nv * 2);
        uint16_t used[64];
        float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        for (; t < ntri; t++, c->ntri++) {
            int need = 0;
            for (int k = 0; k < 3; k++) if (map[w->idx[t * 3 + k]] < 0) need++;
            if (c->nv + need > 64) break;
            if (w->tex >= 0) {
                float nlo[2] = {lo[0], lo[1]}, nhi[2] = {hi[0], hi[1]};
                for (int k = 0; k < 3; k++)
                    for (int a = 0; a < 2; a++) {
                        const float x = w->v[w->idx[t * 3 + k]].uv[a] * (a ? th : tw);
                        nlo[a] = fminf(nlo[a], x); nhi[a] = fmaxf(nhi[a], x);
                    }
                const bool wide = nhi[0] - nlo[0] > 900 || nhi[1] - nlo[1] > 900;
                if (wide && c->ntri) break;
                if (wide) uv_wide++;
                memcpy(lo, nlo, 8); memcpy(hi, nhi, 8);
            }
            for (int k = 0; k < 3; k++) {
                int v = w->idx[t * 3 + k];
                if (map[v] < 0) { used[c->nv] = v; map[v] = c->nv++; }
                w->local[t * 3 + k] = map[v];
            }
        }
        // whole texture repeats can be taken off so coordinates fit int16
        float u0 = 1e9f, v0 = 1e9f;
        for (uint32_t i = 0; i < c->nv; i++) {
            u0 = fminf(u0, w->v[used[i]].uv[0]);
            v0 = fminf(v0, w->v[used[i]].uv[1]);
        }
        u0 = floorf(u0); v0 = floorf(v0);
        if (w->tex >= 0 && tex[w->tex].wrap_s) u0 = 0;
        if (w->tex >= 0 && tex[w->tex].wrap_t) v0 = 0;
        for (uint32_t i = 0; i < c->nv; i++) {
            const Vertex *v = &w->v[used[i]];
            T3DVertPacked *p = &w->packed[out / 2 + i / 2];
            int16_t *pos = (i & 1) ? p->posB : p->posA;
            int16_t *st = (i & 1) ? p->stB : p->stA;
            for (int k = 0; k < 3; k++) pos[k] = clamp16((v->pos[k] - mid[k]) * s);
            st[0] = clamp16(((v->uv[0] - u0) * tw - 0.5f) * 32);
            st[1] = clamp16(((v->uv[1] - v0) * th - 0.5f) * 32);
            T3DVec3 n = {{v->normal[0], v->normal[1], v->normal[2]}};
            uint16_t pn = t3d_vert_pack_normal(&n);
            // as in OpenGL with ambient light only: vertex colour's rgb
            // does not show, its alpha does
            uint32_t col = 0xFFFFFF00u | v->rgba[3];
            if (!(w->flags & F_LIT))
                col = v->rgba[0] << 24 | v->rgba[1] << 16 | v->rgba[2] << 8 | v->rgba[3];
            if (i & 1) { p->normB = pn; p->rgbaB = col; }
            else { p->normA = pn; p->rgbaA = col; }
        }
        out += (c->nv + 1) & ~1;
        verts_loaded += c->nv;
    }
    free(map);
}

static void setup(void)
{
    t3d_init((T3DInitParams){});
    viewport = t3d_viewport_create_buffered(3);
    for (int i = 0; i < ndraw; i++) prepare(&draw[i]);
}

static void render(void)
{
    t3d_frame_start();
    t3d_viewport_attach(&viewport);
    rdpq_clear(RGBA32(0, 0, 0, 255));
    rdpq_clear_z(ZBUF_MAX);
    const float *cur_view = NULL, *cur_proj = NULL;
    int cur_tex = -2;
    uint32_t cur_state = ~0u;
    t3d_matrix_push_pos(1);
    for (int i = 0; i < ndraw; i++) {
        const Draw *w = &draw[i];
        t3d_tri_sync();
        if (!cur_view || memcmp(cur_view, w->view, 64) || memcmp(cur_proj, w->proj, 64)) {
            cur_view = w->view; cur_proj = w->proj;
            memcpy(&view, w->view, 64); memcpy(&proj, w->proj, 64);
            const float n = -proj.m[3][2] / proj.m[2][2];
            const float f = proj.m[2][2] * n / (proj.m[2][2] - 1);
            viewport.matProj = proj;     // both before the frustum is built
            t3d_viewport_set_view_matrix(&viewport, &view);
            t3d_viewport_set_w_normalize(&viewport, n, f);
            t3d_viewport_attach(&viewport);
        }
        const uint32_t state = (w->flags & (F_LIT | F_CULL | F_ZBUF | F_ZWRITE)) |
            (w->tex >= 0 ? F_TEX : 0) | (IS_BLEND(w->type) ? 1u << 16 : 0);
        if (state != cur_state) {
            cur_state = state; cur_tex = -2;
            rdpq_sync_pipe();
            rdpq_set_mode_standard();
            rdpq_mode_begin();
            rdpq_mode_filter(FILTER_BILINEAR);
            rdpq_mode_dithering(DITHER_SQUARE_SQUARE);   // as GL_DITHER
            rdpq_mode_persp(true);
            rdpq_mode_zbuf(w->flags & F_ZBUF, w->flags & F_ZWRITE);
            rdpq_mode_combiner(w->tex >= 0 ? RDPQ_COMBINER_TEX_SHADE : RDPQ_COMBINER_SHADE);
            if (IS_BLEND(w->type)) {
                rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
                rdpq_mode_alphacompare(1);
            }
            rdpq_mode_end();
            // ground decals (shadows) a little towards the camera
            t3d_state_set_depth_offset(IS_BLEND(w->type) ? -0x20 : 0);
            uint8_t amb[4] = {255, 255, 255, 255};
            if (w->flags & F_LIT)
                for (int k = 0; k < 3; k++) amb[k] = ambient[k] * 255;
            t3d_light_set_ambient(amb);
            t3d_light_set_count(0);
            t3d_state_set_drawflags((w->flags & F_ZBUF ? T3D_FLAG_DEPTH : 0) |
                (w->tex >= 0 ? T3D_FLAG_TEXTURED : 0) | T3D_FLAG_SHADED |
                (w->flags & F_CULL ? T3D_FLAG_CULL_FRONT : 0));
        }
        if (w->tex != cur_tex && w->tex >= 0) {
            rdpq_texparms_t p; repeats(&p, &tex[w->tex]);
            rdpq_sync_pipe();
            rdpq_sync_tile();
            rdpq_sprite_upload(TILE0, tex[w->tex].spr, &p);
        }
        cur_tex = w->tex;
        t3d_matrix_set(w->model, true);
        for (int c = 0; c < w->nchunks; c++) {
            const Chunk *k = &w->chunks[c];
            t3d_vert_load(&w->packed[k->first], 0, (k->nv + 1) & ~1);
            const uint8_t *ix = &w->local[k->tri0 * 3];
            for (uint32_t t = 0; t < k->ntri; t++, ix += 3)
                t3d_tri_draw(ix[0], ix[1], ix[2]);
            t3d_tri_sync();
        }
    }
    t3d_matrix_pop(1);
}
#endif

int main(void)
{
    debug_init_isviewer();
    debug_init_usblog();
    dfs_init(DFS_DEFAULT_LOCATION);
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 3, GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    surface_t zbuf = surface_alloc(FMT_RGBA16, 320, 240);
    load();
    setup();
    debugf("loaded: %d textures, %d draws, %d triangles, %d vertex loads, %d uv clamped, %d triangles too wide\n",
           ntex, ndraw, tris_total, verts_loaded, uv_clamped, uv_wide);
    uint64_t cpu = 0, total = 0;
    for (int frame = 1;; frame++) {
        surface_t *fb = display_get();
        rspq_wait();
        const uint32_t t0 = TICKS_READ();
        rdpq_attach(fb, &zbuf);
        render();
        rdpq_detach();
        const uint32_t t1 = TICKS_READ();
        rspq_wait();
        const uint32_t t2 = TICKS_READ();
        display_show(fb);
        cpu += TICKS_DISTANCE(t0, t1);
        total += TICKS_DISTANCE(t0, t2);
        if (frame % 60 == 0) {
            debugf("%s: cpu %.1f ms, frame done after %.1f ms (avg of 60)\n",
                   T3D ? "tiny3d" : "opengl",
                   TICKS_TO_US(cpu / 60) / 1000.0, TICKS_TO_US(total / 60) / 1000.0);
            cpu = total = 0;
        }
    }
}
