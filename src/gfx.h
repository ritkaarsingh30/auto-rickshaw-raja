#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include "game.h"

typedef struct { float x, y, z; } V3;

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 v3add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v3sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v3scale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v3dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 v3cross(V3 a, V3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

/* surface patterns for gfx_quad */
enum {
    PAT_FLAT = 0,
    PAT_WINDOWS,      /* building facade: window grid, lit at night */
    PAT_SHOPS,        /* ground floor shop shutters + upper windows */
    PAT_STRIPES,      /* awning / decorated stripes, u based */
    PAT_GLOW,         /* additive, no depth write (beams, lights) */
    PAT_BUSWIN,       /* bus window band */
    PAT_POSTER,       /* billboard poster */
    PAT_CHECKER,      /* kerb style black/yellow */
    PAT_SHADOW,       /* darken destination, no depth write */
};

typedef struct {
    V3 pos;
    V3 fwd, right, up;
    float focal;
    /* environment */
    uint32_t fog;         /* fog color */
    float fog_near, fog_far;
    V3 sun;               /* direction towards sun (normalized) */
    float ambient, diffuse;
    float night;          /* 0 day .. 1 night */
    uint32_t sky_top, sky_hor;
    float time_s;         /* animation clock */
} Camera;

extern Camera g_cam;
extern float g_zbuf[SW * SH];

void gfx_set_camera(V3 pos, float yaw, float pitch, float hfov_deg);
void gfx_clear_sky(void);

/* project a world point; returns 0 if behind camera */
int  gfx_project(V3 p, float *sx, float *sy, float *depth);

/* camera-space depth of a point (for culling) */
static inline float gfx_depth(V3 p) { return v3dot(v3sub(p, g_cam.pos), g_cam.fwd); }

/* draw a planar quad p0..p3 (any winding) with outward normal n.
 * uw, vh: size of the quad in meters for patterns (u along p0->p1, v along p0->p3).
 * cull: skip if facing away. */
void gfx_quad(V3 p0, V3 p1, V3 p2, V3 p3, V3 n, uint32_t col, int pat, float uw, float vh, int cull);
void gfx_tri(V3 p0, V3 p1, V3 p2, uint32_t col, int lit);

/* hexahedron: c[0..3] bottom ring, c[4..7] top ring (same order) */
void gfx_hex(const V3 *c, uint32_t col_sides, uint32_t col_top, int pat_sides);
extern uint32_t g_pat_seed;   /* per-surface variation seed for patterns */
extern uint32_t g_pat_alt;    /* secondary pattern color */
/* axis-aligned box */
void gfx_box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t col, int pat);

/* billboard style ground-aligned decals: none; 2D helpers */
void gfx_rect(int x, int y, int w, int h, uint32_t col);
void gfx_rect_blend(int x, int y, int w, int h, uint32_t col, int alpha /*0..256*/);
void gfx_text(int x, int y, const char *s, uint32_t col);
void gfx_text_shadow(int x, int y, const char *s, uint32_t col);
void gfx_text_big(int x, int y, const char *s, uint32_t col, int scale);
int  gfx_text_width(const char *s, int scale);
void gfx_line(int x0, int y0, int x1, int y1, uint32_t col);
void gfx_pset(int x, int y, uint32_t col);

uint32_t col_lerp(uint32_t a, uint32_t b, float t);
uint32_t col_scale(uint32_t c, float s);

/* surface shading for current camera: light factor for normal */
float gfx_light(V3 n);

#endif
