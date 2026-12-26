// N64: draws STK's plain opaque meshes with Tiny3D instead of libdragon's
// OpenGL (n64/compat/src/t3d_n64.c). Everything else stays on OpenGL, in the
// same frame and depth buffer. The caller is COpenGLDriver::drawMeshBuffer.
#ifndef STK_N64_T3D_H
#define STK_N64_T3D_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum
{
    STK_T3D_CULL_BACKFACE  = 1,
    STK_T3D_CULL_FRONTFACE = 2,
    STK_T3D_ZTEST          = 4,
    STK_T3D_ZWRITE         = 8,
    STK_T3D_BILINEAR       = 16
};

typedef struct
{
    const float *world, *view, *proj;   // 16 floats, as Irrlicht keeps them
    const uint8_t *vertices;            // Irrlicht vertices: position at 0,
    uint32_t stride;                    // colour (ARGB) at 24, uv at 28
    uint32_t changed_id;                // the buffer's vertex data version
    float box_min[3], box_max[3];       // of the whole buffer
    // shade = base + scale * vertex colour, per channel, 0..1: what GL's
    // lighting gives with ambient light only
    float base[3], scale[3];
    // or, with a directional light (sun != 0): Tiny3D lights the vertices,
    // shade = (ambient + sun_color * max(0, normal . sun_dir)) * colour. That
    // equals GL's result only for white vertex colours; others are refused
    uint32_t sun;
    float ambient[3], sun_color[3], sun_dir[3];     // dir: towards the sun
    const void *sprite;                 // sprite_t*, NULL: untextured
    uint16_t wrap_s, wrap_t;            // 0: repeat
    uint32_t flags;
} stk_t3d_mesh;

// Call before the code pool takes the free memory (and after each new race:
// it forgets the converted meshes).
void stk_n64_t3d_reset(void);
// Once per displayed frame.
void stk_n64_t3d_frame(void);

// One mesh: begin, add each visible run of triangles, then draw. add returns
// 0 if the run can't be drawn this way; the caller then draws the whole mesh
// with OpenGL instead of calling draw.
int  stk_n64_t3d_begin(const stk_t3d_mesh *mesh);
int  stk_n64_t3d_add(const uint16_t *indices, uint32_t triangles);
void stk_n64_t3d_draw(void);

#ifdef __cplusplus
}
#endif
#endif
