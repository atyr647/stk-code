// N64: STK's plain opaque meshes drawn with Tiny3D (MIT,
// github.com/HailToDodongo/tiny3d). See stk_n64_t3d.h.
//
// Irrlicht keeps float vertices; Tiny3D wants packed 16-bit ones in blocks of
// at most 70. Each run of triangles the driver finds visible is converted the
// first time it is seen into a fixed-size ring, so the memory this takes does
// not grow with the track.
#include <libdragon.h>
#include <GL/gl_integration.h>
#include <t3d/t3d.h>
#include <t3d/t3dmath.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "stk_n64_t3d.h"

#define ARENA_BYTES  (160 * 1024)
#define SLOTS        512            // power of two
#define MAX_CHUNKS   6
#define CHUNK_VERTS  64
#define MAX_RUN_TRIS 64
#define MAX_RUNS     256            // visible runs of one mesh
#define FRAMES_KEPT  3              // the RSP may still be reading these
#define MATRICES     96             // meshes per frame

typedef struct
{
    const uint16_t *key;            // the run's indices; NULL: empty
    const uint8_t *vertices;
    uint32_t changed_id, look;      // look: shade and texture it was made for
    uint32_t offset, size, frame;
    uint8_t nchunks;
    uint8_t nv[MAX_CHUNKS], ntri[MAX_CHUNKS];
} Entry;

static uint8_t *g_arena;
static uint32_t g_head;
static Entry g_slot[SLOTS];
static uint32_t g_frame = FRAMES_KEPT + 1;
static int g_up;

static T3DViewport g_viewport;
static T3DMat4FP *g_models;         // [FRAMES_KEPT][MATRICES]
static uint32_t g_model_n;
static float g_view[16], g_proj[16];
static uint32_t g_attached_frame;

static stk_t3d_mesh g_mesh;
static float g_mid[3], g_scale;
static uint32_t g_look;
static const Entry *g_run[MAX_RUNS];
static uint32_t g_runs;

static uint32_t g_drawn_tris, g_refused, g_converted;

void stk_n64_t3d_reset(void)
{
    if (!g_up)
    {
        t3d_init((T3DInitParams){0});
        g_viewport = t3d_viewport_create_buffered(8);
        g_arena = memalign(16, ARENA_BYTES);
        g_models = malloc_uncached(sizeof(T3DMat4FP) * MATRICES * FRAMES_KEPT);
        assertf(g_arena && g_models, "t3d: out of memory");
        g_up = 1;
    }
    rspq_wait();
    memset(g_slot, 0, sizeof(g_slot));
    g_head = 0;
}

void stk_n64_t3d_frame(void)
{
    g_frame++;
    g_model_n = 0;
    if (g_up && g_frame % 128 == 0)
    {
        fprintf(stderr, "t3d: %lu triangles drawn, %lu runs converted, %lu meshes left to GL\n",
               (unsigned long)g_drawn_tris, (unsigned long)g_converted,
               (unsigned long)g_refused);
        g_drawn_tris = g_converted = g_refused = 0;
    }
}

int stk_n64_t3d_begin(const stk_t3d_mesh *mesh)
{
    if (!g_up || g_model_n >= MATRICES)
        return 0;
    g_mesh = *mesh;
    g_runs = 0;
    // positions relative to the mesh's centre, times a power of two: the
    // RSP's matrices are fixed point, and large coordinates lose precision
    float big = 0.001f;
    for (int k = 0; k < 3; k++)
    {
        g_mid[k] = (mesh->box_min[k] + mesh->box_max[k]) * 0.5f;
        big = fmaxf(big, (mesh->box_max[k] - mesh->box_min[k]) * 0.5f);
    }
    g_scale = 1;
    while (g_scale * 2 * big < 32000 && g_scale < 64) g_scale *= 2;
    while (g_scale * big > 32000) g_scale *= 0.5f;

    // what a converted run depends on besides its vertices
    uint32_t h = 2166136261u ^ mesh->sun, w;
    for (int k = 0; k < 6; k++)
    {
        memcpy(&w, k < 3 ? &mesh->base[k] : &mesh->scale[k - 3], 4);
        h = (h ^ w) * 16777619u;
    }
    const sprite_t *spr = mesh->sprite;
    if (spr)
        h = (h ^ (spr->width << 16 | spr->height)) * 16777619u;
    g_look = (h ^ (mesh->wrap_s << 16 | mesh->wrap_t)) * 16777619u;
    return 1;
}

// room for `size` bytes in the ring, or NULL while it is all in use
static uint8_t *ring_alloc(uint32_t size, uint32_t *offset)
{
    if (size > ARENA_BYTES / 4)
        return NULL;
    uint32_t at = g_head + size > ARENA_BYTES ? 0 : g_head;
    for (int i = 0; i < SLOTS; i++)
    {
        const Entry *e = &g_slot[i];
        if (!e->key || e->offset >= at + size || e->offset + e->size <= at)
            continue;
        if (e->frame + FRAMES_KEPT > g_frame)
            return NULL;
    }
    for (int i = 0; i < SLOTS; i++)
    {
        Entry *e = &g_slot[i];
        if (e->key && e->offset < at + size && e->offset + e->size > at)
            e->size = 0;            // stale; the slot is reused below
    }
    g_head = at + size;
    *offset = at;
    return g_arena + at;
}

static int16_t to16(float f)
{
    return (int16_t)(f < 0 ? f - 0.5f : f + 0.5f);
}

static uint8_t shade(float f)
{
    return f >= 1 ? 255 : f <= 0 ? 0 : (uint8_t)(f * 255 + 0.5f);
}

static int convert(Entry *e, const uint16_t *idx, uint32_t ntri)
{
    static uint16_t used[MAX_CHUNKS][CHUNK_VERTS];
    static uint8_t local[MAX_RUN_TRIS * 3];
    const uint8_t *v = g_mesh.vertices;
    const uint32_t stride = g_mesh.stride;

    if (g_mesh.sun)
        for (uint32_t i = 0; i < ntri * 3; i++)
        {
            uint32_t argb;
            memcpy(&argb, v + idx[i] * stride + 24, 4);
            if ((argb & 0x00FFFFFF) != 0x00FFFFFF)
                return 0;
        }

    int nchunks = 0;
    uint32_t t = 0, packed = 0;
    while (t < ntri)
    {
        if (nchunks == MAX_CHUNKS)
            return 0;
        uint16_t *u = used[nchunks];
        uint32_t nv = 0, n = 0;
        for (; t < ntri; t++, n++)
        {
            int at[3], added = 0;
            for (int k = 0; k < 3; k++)
            {
                const uint16_t want = idx[t * 3 + k];
                uint32_t j = 0;
                while (j < nv + added && u[j] != want)
                    j++;
                if (j == nv + added)
                {
                    if (j == CHUNK_VERTS) { added = -1; break; }
                    u[j] = want;
                    added++;
                }
                at[k] = j;
            }
            if (added < 0)
                break;
            nv += added;
            for (int k = 0; k < 3; k++)
                local[t * 3 + k] = at[k];
        }
        e->nv[nchunks] = nv;
        e->ntri[nchunks] = n;
        packed += (nv + 1) / 2;
        nchunks++;
    }

    const uint32_t size = (packed * sizeof(T3DVertPacked) + ntri * 3 + 15) & ~15u;
    uint32_t offset;
    uint8_t *mem = ring_alloc(size, &offset);
    if (!mem)
        return 0;
    T3DVertPacked *out = (T3DVertPacked *)mem;
    const sprite_t *spr = g_mesh.sprite;
    const float tw = spr ? spr->width : 0, th = spr ? spr->height : 0;
    const float half = (g_mesh.flags & STK_T3D_BILINEAR) ? 0.5f : 0.0f;

    for (int c = 0; c < nchunks; c++)
    {
        const uint32_t nv = e->nv[c];
        // whole texture repeats can be taken off, so coordinates fit 16 bits
        float u0 = 0, v0 = 0;
        if (spr && (!g_mesh.wrap_s || !g_mesh.wrap_t))
        {
            float mu = 1e9f, mv = 1e9f;
            for (uint32_t i = 0; i < nv; i++)
            {
                const float *uv = (const float *)(v + used[c][i] * stride + 28);
                mu = fminf(mu, uv[0]);
                mv = fminf(mv, uv[1]);
            }
            if (!g_mesh.wrap_s) u0 = floorf(mu);
            if (!g_mesh.wrap_t) v0 = floorf(mv);
        }
        for (uint32_t i = 0; i < nv; i++)
        {
            const uint8_t *src = v + used[c][i] * stride;
            const float *pos = (const float *)src;
            const float *uv = (const float *)(src + 28);
            T3DVertPacked *p = &out[i / 2];
            int16_t *dp = (i & 1) ? p->posB : p->posA;
            int16_t *st = (i & 1) ? p->stB : p->stA;
            for (int k = 0; k < 3; k++)
                dp[k] = to16((pos[k] - g_mid[k]) * g_scale);
            float s = spr ? ((uv[0] - u0) * tw - half) * 32 : 0;
            float tt = spr ? ((uv[1] - v0) * th - half) * 32 : 0;
            if (!(fabsf(s) < 32767 && fabsf(tt) < 32767))
                return 0;
            st[0] = to16(s);
            st[1] = to16(tt);
            const uint8_t *argb = src + 24;
            uint32_t col = 0xFF;
            uint16_t norm = 0;
            if (g_mesh.sun)
            {
                const float *n = (const float *)(src + 12);
                const T3DVec3 nv3 = {{n[0], n[1], n[2]}};
                norm = t3d_vert_pack_normal(&nv3);
                col = 0xFFFFFFFF;
            }
            else
                for (int k = 0; k < 3; k++)
                    col |= (uint32_t)shade(g_mesh.base[k] + g_mesh.scale[k] *
                        (argb[k + 1] * (1.0f / 255))) << (24 - 8 * k);
            if (i & 1) { p->rgbaB = col; p->normB = norm; }
            else       { p->rgbaA = col; p->normA = norm; }
        }
        if (nv & 1)                 // vertices load in pairs
        {
            T3DVertPacked *p = &out[nv / 2];
            memcpy(p->posB, p->posA, sizeof(p->posB));
            memcpy(p->stB, p->stA, sizeof(p->stB));
            p->rgbaB = p->rgbaA;
            p->normB = p->normA;
        }
        out += (nv + 1) / 2;
    }
    memcpy(out, local, ntri * 3);
    data_cache_hit_writeback(mem, size);
    e->offset = offset;
    e->size = size;
    e->nchunks = nchunks;
    g_converted++;
    return 1;
}

int stk_n64_t3d_add(const uint16_t *idx, uint32_t ntri)
{
    if (g_runs == MAX_RUNS || ntri > MAX_RUN_TRIS)
        goto refuse;
    const uint32_t first = ((uint32_t)idx >> 4) * 2654435761u >> 16;
    Entry *e = NULL, *spare = NULL;
    for (int probe = 0; probe < 8; probe++)
    {
        Entry *s = &g_slot[(first + probe) & (SLOTS - 1)];
        if (s->key == idx)
        {
            e = s;
            break;
        }
        if (!spare && (!s->key || !s->size || s->frame + FRAMES_KEPT <= g_frame))
            spare = s;
    }
    if (!e || !e->size || e->vertices != g_mesh.vertices ||
        e->changed_id != g_mesh.changed_id || e->look != g_look)
    {
        // a new entry, or one made for other data: not while in use
        if (e && e->size && e->frame + FRAMES_KEPT > g_frame)
            goto refuse;
        if (!e)
            e = spare;
        if (!e)
            goto refuse;
        e->key = NULL;              // ring_alloc must not see the old one
        e->size = 0;
        if (!convert(e, idx, ntri))
            goto refuse;
        e->key = idx;
        e->vertices = g_mesh.vertices;
        e->changed_id = g_mesh.changed_id;
        e->look = g_look;
    }
    e->frame = g_frame;
    g_run[g_runs++] = e;
    return 1;
refuse:
    g_refused++;
    return 0;
}

void stk_n64_t3d_draw(void)
{
    if (!g_runs)
        return;
    const uint32_t flags = g_mesh.flags;

    if (g_attached_frame != g_frame || memcmp(g_view, g_mesh.view, 64) ||
        memcmp(g_proj, g_mesh.proj, 64))
    {
        g_attached_frame = g_frame;
        memcpy(g_view, g_mesh.view, 64);
        memcpy(g_proj, g_mesh.proj, 64);
        T3DMat4 view;
        memcpy(&view, g_view, 64);
        memcpy(&g_viewport.matProj, g_proj, 64);    // before the view: both
        const float n = -g_proj[14] / g_proj[10];   // build the frustum
        const float f = g_proj[10] * n / (g_proj[10] - 1);
        t3d_viewport_set_view_matrix(&g_viewport, &view);
        t3d_viewport_set_w_normalize(&g_viewport, n, f);
    }
    t3d_viewport_attach(&g_viewport);

    rdpq_set_mode_standard();
    rdpq_mode_begin();
    rdpq_mode_filter((flags & STK_T3D_BILINEAR) ? FILTER_BILINEAR : FILTER_POINT);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
    rdpq_mode_persp(true);
    rdpq_mode_zbuf(flags & STK_T3D_ZTEST, flags & STK_T3D_ZWRITE);
    rdpq_mode_combiner(g_mesh.sprite ? RDPQ_COMBINER_TEX_SHADE : RDPQ_COMBINER_SHADE);
    rdpq_mode_end();
    if (g_mesh.sprite)
    {
        rdpq_texparms_t p = {0};
        p.s.repeats = g_mesh.wrap_s ? 1 : REPEAT_INFINITE;
        p.t.repeats = g_mesh.wrap_t ? 1 : REPEAT_INFINITE;
        rdpq_sync_tile();
        rdpq_sprite_upload(TILE0, (sprite_t *)g_mesh.sprite, &p);
    }
    t3d_state_set_depth_offset(0);
    uint8_t amb[4] = {255, 255, 255, 255};  // the shade is in the colours
    if (g_mesh.sun)
    {
        uint8_t col[4] = {0, 0, 0, 255};
        for (int k = 0; k < 3; k++)
        {
            amb[k] = shade(g_mesh.ambient[k]);
            col[k] = shade(g_mesh.sun_color[k]);
        }
        const T3DVec3 dir = {{g_mesh.sun_dir[0], g_mesh.sun_dir[1],
                              g_mesh.sun_dir[2]}};
        t3d_light_set_directional(0, col, &dir);
    }
    t3d_light_set_ambient(amb);
    t3d_light_set_count(g_mesh.sun ? 1 : 0);
    t3d_state_set_drawflags(T3D_FLAG_SHADED |
        ((flags & STK_T3D_ZTEST) ? T3D_FLAG_DEPTH : 0) |
        (g_mesh.sprite ? T3D_FLAG_TEXTURED : 0) |
        // STK's triangles are wound the other way round from Tiny3D's
        ((flags & STK_T3D_CULL_BACKFACE) ? T3D_FLAG_CULL_FRONT : 0) |
        ((flags & STK_T3D_CULL_FRONTFACE) ? T3D_FLAG_CULL_BACK : 0));

    T3DMat4 m;
    memcpy(&m, g_mesh.world, 64);
    for (int r = 0; r < 4; r++)
        m.m[3][r] += m.m[0][r] * g_mid[0] + m.m[1][r] * g_mid[1] +
                     m.m[2][r] * g_mid[2];
    const float inv = 1.0f / g_scale;
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 4; r++)
            m.m[c][r] *= inv;
    T3DMat4FP *model =
        &g_models[(g_frame % FRAMES_KEPT) * MATRICES + g_model_n++];
    t3d_mat4_to_fixed(model, &m);

    t3d_matrix_push_pos(1);
    t3d_matrix_set(model, true);
    for (uint32_t i = 0; i < g_runs; i++)
    {
        const Entry *e = g_run[i];
        const T3DVertPacked *v = (const T3DVertPacked *)(g_arena + e->offset);
        uint32_t packed = 0;
        for (int c = 0; c < e->nchunks; c++)
            packed += (e->nv[c] + 1) / 2;
        const uint8_t *ix = (const uint8_t *)(v + packed);
        for (int c = 0; c < e->nchunks; c++)
        {
            t3d_vert_load(v, 0, (e->nv[c] + 1) & ~1);
            for (uint32_t t = 0; t < e->ntri[c]; t++, ix += 3)
                t3d_tri_draw(ix[0], ix[1], ix[2]);
            t3d_tri_sync();
            v += (e->nv[c] + 1) / 2;
            g_drawn_tris += e->ntri[c];
        }
    }
    t3d_matrix_pop(1);
    gl_context_begin();             // OpenGL must load its texture again
}
