/* Software 3D renderer: flat shaded, z-buffered, perspective-correct patterns */
#include <math.h>
#include <string.h>
#include "gfx.h"
#include "font8x8.h"

uint32_t g_fb[SW * SH];
float g_zbuf[SW * SH];
Camera g_cam;
uint32_t g_pat_seed;
uint32_t g_pat_alt = 0x404040;

#define ZNEAR 0.2f

static float kx_clip, ky_clip;

uint32_t col_lerp(uint32_t a, uint32_t b, float t)
{
    if (t <= 0) return a;
    if (t >= 1) return b;
    int it = (int)(t * 256.0f);
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    int r = ar + (((br - ar) * it) >> 8);
    int g = ag + (((bg - ag) * it) >> 8);
    int bl = ab + (((bb - ab) * it) >> 8);
    return (uint32_t)((r << 16) | (g << 8) | bl);
}

uint32_t col_scale(uint32_t c, float s)
{
    int is = (int)(s * 256.0f);
    int r = (((c >> 16) & 255) * is) >> 8;
    int g = (((c >> 8) & 255) * is) >> 8;
    int b = ((c & 255) * is) >> 8;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    return (uint32_t)((r << 16) | (g << 8) | b);
}

static inline uint32_t col_add(uint32_t a, uint32_t b)
{
    int r = ((a >> 16) & 255) + ((b >> 16) & 255);
    int g = ((a >> 8) & 255) + ((b >> 8) & 255);
    int bl = (a & 255) + (b & 255);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (bl > 255) bl = 255;
    return (uint32_t)((r << 16) | (g << 8) | bl);
}

void gfx_set_camera(V3 pos, float yaw, float pitch, float hfov_deg)
{
    Camera *c = &g_cam;
    float cp = cosf(pitch), sp = sinf(pitch);
    float cy = cosf(yaw), sy = sinf(yaw);
    c->pos = pos;
    c->fwd = v3(sy * cp, sp, cy * cp);
    c->right = v3(cy, 0, -sy);
    c->up = v3cross(c->fwd, c->right);
    c->focal = (SW * 0.5f) / tanf(hfov_deg * 0.5f * 3.14159265f / 180.0f);
    kx_clip = (SW * 0.5f + 2) / c->focal;
    ky_clip = (SH * 0.5f + 2) / c->focal;
}

float gfx_light(V3 n)
{
    float d = v3dot(n, g_cam.sun);
    if (d < 0) d = 0;
    return g_cam.ambient + g_cam.diffuse * d + 0.08f * n.y;
}

int gfx_project(V3 p, float *sx, float *sy, float *depth)
{
    V3 d = v3sub(p, g_cam.pos);
    float z = v3dot(d, g_cam.fwd);
    if (z < ZNEAR) return 0;
    float x = v3dot(d, g_cam.right), y = v3dot(d, g_cam.up);
    float iz = g_cam.focal / z;
    *sx = SW * 0.5f + x * iz;
    *sy = SH * 0.5f - y * iz;
    if (depth) *depth = z;
    return 1;
}

/* ---------------------------------------------------------------- sky */

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

void gfx_clear_sky(void)
{
    Camera *c = &g_cam;
    int x, y;
    for (y = 0; y < SH; y++) {
        float a = (SH * 0.5f - (y + 0.5f)) / c->focal;
        V3 d = v3add(c->fwd, v3scale(c->up, a));
        float len = sqrtf(v3dot(d, d));
        float elev = d.y / len;
        uint32_t col;
        if (elev < 0) col = c->fog;
        else {
            float t = elev * 2.2f;
            if (t > 1) t = 1;
            col = col_lerp(c->fog, c->sky_hor, elev * 12.0f);
            col = col_lerp(col, c->sky_top, t);
        }
        uint32_t *row = g_fb + y * SW;
        for (x = 0; x < SW; x++) row[x] = col;
    }
    memset(g_zbuf, 0, sizeof(g_zbuf));

    /* stars */
    if (c->night > 0.3f) {
        int i;
        uint32_t sc = col_scale(0xffffff, (c->night - 0.3f) * 1.4f);
        for (i = 0; i < 160; i++) {
            uint32_t h = hash32(i * 7919 + 13);
            float az = (h & 0xffff) / 65536.0f * 6.2831853f;
            float el = 0.08f + ((h >> 16) & 0x3ff) / 1024.0f * 1.3f;
            V3 dir = v3(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el));
            float sx, sy;
            if (gfx_project(v3add(c->pos, v3scale(dir, 1000)), &sx, &sy, 0)) {
                int ix = (int)sx, iy = (int)sy;
                if (ix >= 0 && ix < SW && iy >= 0 && iy < SH) g_fb[iy * SW + ix] = col_lerp(g_fb[iy * SW + ix], sc, 0.8f);
            }
        }
    }

    /* sun / moon disc */
    {
        V3 s = c->sun;
        uint32_t scol = 0xfff2c0;
        if (s.y < 0.0f) { s = v3scale(s, -1); scol = 0xdde4f0; }  /* moon on the other side */
        float sx, sy;
        if (s.y > -0.05f && gfx_project(v3add(c->pos, v3scale(s, 1000)), &sx, &sy, 0)) {
            int r = 7, yy, xx;
            for (yy = -r - 4; yy <= r + 4; yy++)
                for (xx = -r - 4; xx <= r + 4; xx++) {
                    int px = (int)sx + xx, py = (int)sy + yy;
                    if (px < 0 || px >= SW || py < 0 || py >= SH) continue;
                    int d2 = xx * xx + yy * yy;
                    uint32_t *p = &g_fb[py * SW + px];
                    if (d2 <= r * r) *p = scol;
                    else if (d2 <= (r + 4) * (r + 4)) *p = col_lerp(*p, scol, 0.25f);
                }
        }
    }
}

/* ---------------------------------------------------------- rasterizer */

typedef struct { float x, y, iz, uz, vz; } SV;
typedef struct { float x, y, z, u, v; } CV;   /* camera space vertex */

static int g_pat;
static uint32_t g_c0, g_c1, g_c2;   /* main, alt, night lit */
static float g_fogf;

static inline uint32_t pattern_color(float u, float v)
{
    switch (g_pat) {
    case PAT_WINDOWS: {
        float fu = u * (1.0f / 3.0f), fv = v * (1.0f / 3.2f);
        int iu = (int)fu, iv = (int)fv;
        float ru = fu - iu, rv = fv - iv;
        if (u < 0 || v < 0.8f) return g_c0;
        if (ru > 0.28f && ru < 0.72f && rv > 0.3f && rv < 0.78f) {
            uint32_t h = hash32(g_pat_seed ^ (iu * 73856093u) ^ (iv * 19349663u));
            if ((h & 3) && g_cam.night > 0.35f) return g_c2;
            return g_c1;
        }
        if (rv < 0.12f) return col_scale(g_c0, 0.82f);  /* floor slab line */
        return g_c0;
    }
    case PAT_SHOPS: {
        if (v < 3.4f) {
            if (v > 2.6f) return g_c2;   /* signboard band */
            float fu = u * (1.0f / 4.0f);
            int iu = (int)fu;
            float ru = fu - iu;
            if (ru < 0.08f) return g_c0;   /* pillar */
            /* shutter grooves */
            int gv = (int)(v * 6.0f);
            uint32_t h = hash32(g_pat_seed + iu * 31);
            if (h & 1) /* open shop: dark interior */
                return (v < 2.2f) ? 0x2a2018 : g_c0;
            return (gv & 1) ? 0x8a8f94 : 0x9ea3a8;
        }
        {
            float fu = u * (1.0f / 3.0f), fv = (v - 3.4f) * (1.0f / 3.2f);
            int iu = (int)fu, iv = (int)fv;
            float ru = fu - iu, rv = fv - iv;
            if (ru > 0.25f && ru < 0.75f && rv > 0.3f && rv < 0.8f) {
                uint32_t h = hash32(g_pat_seed ^ (iu * 73856093u) ^ (iv * 19349663u));
                if ((h & 3) && g_cam.night > 0.35f) return 0xffd27a;
                return g_c1;
            }
            if (rv < 0.12f) return col_scale(g_c0, 0.8f);
            return g_c0;
        }
    }
    case PAT_STRIPES: {
        int iu = (int)(u * 2.0f + 100.0f);
        return (iu & 1) ? g_c0 : g_c1;
    }
    case PAT_CHECKER: {
        int iu = (int)(u * 2.0f + 100.0f);
        return (iu & 1) ? g_c0 : 0x101010;
    }
    case PAT_BUSWIN: {
        if (v > 1.35f && v < 2.25f) {
            float fu = u * (1.0f / 1.4f);
            float ru = fu - (int)fu;
            if (ru > 0.1f) return g_cam.night > 0.4f ? 0xe8e0a0 : 0x26323c;
        }
        if (v > 0.9f && v < 1.1f) return 0xf0f0f0;
        return g_c0;
    }
    case PAT_POSTER: {
        float bu = u, bv = v;
        if (bv < 0.25f || bv > 3.75f || bu < 0.25f || bu > 5.75f) return 0xf0f0f0;
        /* "movie poster": diagonal bands + hero face */
        float dx = bu - 4.2f, dy = bv - 2.1f;
        if (dx * dx + dy * dy < 1.0f) return 0xe0a070;
        if (dx * dx + (dy - 0.9f) * (dy - 0.9f) < 0.8f) return 0x201010;
        if (bv < 1.1f && bu < 3.4f) return 0xfff0a0;
        int k = (int)((bu + bv) * 1.2f);
        return (k & 1) ? g_c0 : g_c1;
    }
    }
    return g_c0;
}

static inline uint32_t fogc(uint32_t c)
{
    return col_lerp(c, g_cam.fog, g_fogf);
}

static void raster(const SV *a, const SV *b, const SV *c)
{
    float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    if (area > -1e-5f && area < 1e-5f) return;
    if (area < 0) { const SV *t = b; b = c; c = t; area = -area; }

    float miny = a->y, maxy = a->y, minx = a->x, maxx = a->x;
    if (b->y < miny) miny = b->y;
    if (c->y < miny) miny = c->y;
    if (b->y > maxy) maxy = b->y;
    if (c->y > maxy) maxy = c->y;
    if (b->x < minx) minx = b->x;
    if (c->x < minx) minx = c->x;
    if (b->x > maxx) maxx = b->x;
    if (c->x > maxx) maxx = c->x;

    int y0 = (int)ceilf(miny - 0.5f), y1 = (int)floorf(maxy - 0.5f);
    int bx0 = (int)ceilf(minx - 0.5f), bx1 = (int)floorf(maxx - 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > SH - 1) y1 = SH - 1;
    if (bx0 < 0) bx0 = 0;
    if (bx1 > SW - 1) bx1 = SW - 1;
    if (y0 > y1 || bx0 > bx1) return;

    /* edges: E = A*x + B*y + C >= 0 inside */
    float A[3], B[3], C[3];
    const SV *P[3] = { a, b, c };
    int e;
    for (e = 0; e < 3; e++) {
        const SV *p = P[e], *q = P[(e + 1) % 3];
        A[e] = -(q->y - p->y);
        B[e] = (q->x - p->x);
        C[e] = -(A[e] * p->x + B[e] * p->y);
    }

    float inv = 1.0f / area;
    float dy1 = b->y - a->y, dy2 = c->y - a->y, dx1 = b->x - a->x, dx2 = c->x - a->x;
#define GRAD(f, gx, gy) \
    float gx = ((b->f - a->f) * dy2 - (c->f - a->f) * dy1) * inv; \
    float gy = ((c->f - a->f) * dx1 - (b->f - a->f) * dx2) * inv;
    GRAD(iz, zdx, zdy)
    int pat = g_pat;
    float udx = 0, udy = 0, vdx = 0, vdy = 0;
    if (pat != PAT_FLAT && pat != PAT_GLOW && pat != PAT_SHADOW) {
        GRAD(uz, gux, guy)
        GRAD(vz, gvx, gvy)
        udx = gux; udy = guy; vdx = gvx; vdy = gvy;
    }
#undef GRAD

    uint32_t flat = g_c0;
    int y;
    for (y = y0; y <= y1; y++) {
        float yc = y + 0.5f;
        float xl = (float)bx0, xr = (float)bx1;
        int skip = 0;
        for (e = 0; e < 3; e++) {
            float K = B[e] * yc + C[e];
            if (A[e] > 1e-9f) {
                float xb = -K / A[e] - 0.5f;
                if (xb > xl) xl = xb;
            } else if (A[e] < -1e-9f) {
                float xb = -K / A[e] - 0.5f;
                if (xb < xr) xr = xb;
            } else if (K < 0) { skip = 1; break; }
        }
        if (skip) continue;
        int ix0 = (int)ceilf(xl), ix1 = (int)floorf(xr);
        if (ix0 < bx0) ix0 = bx0;
        if (ix1 > bx1) ix1 = bx1;
        if (ix0 > ix1) continue;

        float ox = ix0 + 0.5f - a->x, oy = yc - a->y;
        float iz = a->iz + zdx * ox + zdy * oy;
        uint32_t *fp = g_fb + y * SW + ix0;
        float *zp = g_zbuf + y * SW + ix0;
        int n = ix1 - ix0 + 1;

        if (pat == PAT_FLAT) {
            while (n--) {
                if (iz > *zp) { *zp = iz; *fp = flat; }
                iz += zdx; fp++; zp++;
            }
        } else if (pat == PAT_SHADOW) {
            while (n--) {
                if (iz > *zp) *fp = (*fp >> 1) & 0x7f7f7f;
                iz += zdx; fp++; zp++;
            }
        } else if (pat == PAT_GLOW) {
            while (n--) {
                if (iz > *zp) *fp = col_add(*fp, flat);
                iz += zdx; fp++; zp++;
            }
        } else {
            float uz = a->uz + udx * ox + udy * oy;
            float vz = a->vz + vdx * ox + vdy * oy;
            while (n--) {
                if (iz > *zp) {
                    float z = 1.0f / iz;
                    *zp = iz;
                    *fp = fogc(pattern_color(uz * z, vz * z));
                }
                iz += zdx; uz += udx; vz += vdx; fp++; zp++;
            }
        }
    }
}

/* clip polygon (camera space) against near plane, project and rasterize */
static void draw_poly(CV *in, int n)
{
    CV out[8];
    int m = 0, i;
    for (i = 0; i < n; i++) {
        CV *p = &in[i], *q = &in[(i + 1) % n];
        int pin = p->z >= ZNEAR, qin = q->z >= ZNEAR;
        if (pin) out[m++] = *p;
        if (pin != qin) {
            float t = (ZNEAR - p->z) / (q->z - p->z);
            CV r;
            r.x = p->x + (q->x - p->x) * t;
            r.y = p->y + (q->y - p->y) * t;
            r.z = ZNEAR;
            r.u = p->u + (q->u - p->u) * t;
            r.v = p->v + (q->v - p->v) * t;
            out[m++] = r;
        }
    }
    if (m < 3) return;
    SV s[8];
    for (i = 0; i < m; i++) {
        float iz = 1.0f / out[i].z;
        s[i].x = SW * 0.5f + out[i].x * g_cam.focal * iz;
        s[i].y = SH * 0.5f - out[i].y * g_cam.focal * iz;
        s[i].iz = iz;
        s[i].uz = out[i].u * iz;
        s[i].vz = out[i].v * iz;
    }
    for (i = 1; i + 1 < m; i++) raster(&s[0], &s[i], &s[i + 1]);
}

static inline void to_cam(V3 p, float u, float v, CV *o)
{
    V3 d = v3sub(p, g_cam.pos);
    o->x = v3dot(d, g_cam.right);
    o->y = v3dot(d, g_cam.up);
    o->z = v3dot(d, g_cam.fwd);
    o->u = u;
    o->v = v;
}

static int outside_frustum(const CV *c, int n)
{
    int i, all;
    for (all = 1, i = 0; i < n; i++) if (c[i].z >= ZNEAR) { all = 0; break; }
    if (all) return 1;
    for (all = 1, i = 0; i < n; i++) if (c[i].x <= c[i].z * kx_clip) { all = 0; break; }
    if (all) return 1;
    for (all = 1, i = 0; i < n; i++) if (c[i].x >= -c[i].z * kx_clip) { all = 0; break; }
    if (all) return 1;
    for (all = 1, i = 0; i < n; i++) if (c[i].y <= c[i].z * ky_clip) { all = 0; break; }
    if (all) return 1;
    for (all = 1, i = 0; i < n; i++) if (c[i].y >= -c[i].z * ky_clip) { all = 0; break; }
    return all;
}

static void set_fog(const CV *c, int n)
{
    float z = 0;
    int i;
    for (i = 0; i < n; i++) z += c[i].z;
    z /= n;
    float f = (z - g_cam.fog_near) / (g_cam.fog_far - g_cam.fog_near);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    g_fogf = f;
}

void gfx_quad(V3 p0, V3 p1, V3 p2, V3 p3, V3 n, uint32_t col, int pat, float uw, float vh, int cull)
{
    if (cull && v3dot(n, v3sub(g_cam.pos, p0)) <= 0) return;
    CV c[4];
    to_cam(p0, 0, 0, &c[0]);
    to_cam(p1, uw, 0, &c[1]);
    to_cam(p2, uw, vh, &c[2]);
    to_cam(p3, 0, vh, &c[3]);
    if (outside_frustum(c, 4)) return;
    set_fog(c, 4);
    g_pat = pat;
    if (pat == PAT_SHADOW) {
        g_c0 = 0;
    } else if (pat == PAT_GLOW) {
        g_c0 = col_scale(col, 1.0f - g_fogf);
    } else {
        float l = gfx_light(n);
        if (pat == PAT_FLAT) {
            g_c0 = fogc(col_scale(col, l));
        } else {
            g_c0 = col_scale(col, l);
            g_c1 = col_scale(g_pat_alt, l);
            if (pat == PAT_WINDOWS) g_c2 = 0xffd88a;
            else if (pat == PAT_SHOPS) g_c2 = col_scale(0xffffff & (hash32(g_pat_seed) | 0x404040), 0.4f + l * 0.6f);
            else g_c2 = g_c1;
        }
    }
    draw_poly(c, 4);
}

void gfx_tri(V3 p0, V3 p1, V3 p2, uint32_t col, int lit)
{
    CV c[3];
    to_cam(p0, 0, 0, &c[0]);
    to_cam(p1, 0, 0, &c[1]);
    to_cam(p2, 0, 0, &c[2]);
    if (outside_frustum(c, 3)) return;
    set_fog(c, 3);
    g_pat = PAT_FLAT;
    float l = 1.0f;
    if (lit) {
        V3 n = v3cross(v3sub(p1, p0), v3sub(p2, p0));
        float len = sqrtf(v3dot(n, n));
        if (len > 1e-9f) {
            n = v3scale(n, 1.0f / len);
            if (v3dot(n, v3sub(g_cam.pos, p0)) < 0) n = v3scale(n, -1);
            l = gfx_light(n);
        }
    }
    g_c0 = fogc(col_scale(col, l));
    draw_poly(c, 3);
}

static const int hex_faces[5][4] = {
    { 4, 5, 6, 7 },   /* top */
    { 0, 1, 5, 4 },
    { 1, 2, 6, 5 },
    { 2, 3, 7, 6 },
    { 3, 0, 4, 7 },
};

void gfx_hex(const V3 *c, uint32_t col_sides, uint32_t col_top, int pat_sides)
{
    V3 ctr = v3(0, 0, 0);
    int i;
    for (i = 0; i < 8; i++) ctr = v3add(ctr, c[i]);
    ctr = v3scale(ctr, 1.0f / 8);
    for (i = 0; i < 5; i++) {
        const int *f = hex_faces[i];
        V3 a = c[f[0]], b = c[f[1]], d = c[f[3]];
        V3 e1 = v3sub(b, a), e2 = v3sub(d, a);
        V3 n = v3cross(e1, e2);
        float len = sqrtf(v3dot(n, n));
        if (len < 1e-9f) continue;
        n = v3scale(n, 1.0f / len);
        V3 fc = v3scale(v3add(v3add(a, b), v3add(c[f[2]], d)), 0.25f);
        if (v3dot(n, v3sub(fc, ctr)) < 0) n = v3scale(n, -1);
        if (i == 0)
            gfx_quad(a, b, c[f[2]], d, n, col_top, PAT_FLAT, 0, 0, 1);
        else
            gfx_quad(a, b, c[f[2]], d, n, col_sides, pat_sides,
                     sqrtf(v3dot(e1, e1)), sqrtf(v3dot(e2, e2)), 1);
    }
}

void gfx_box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t col, int pat)
{
    V3 c[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 },
        { x0, y1, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x0, y1, z1 },
    };
    gfx_hex(c, col, col, pat);
}

/* ------------------------------------------------------------------ 2D */

void gfx_pset(int x, int y, uint32_t col)
{
    if ((unsigned)x < SW && (unsigned)y < SH) g_fb[y * SW + x] = col;
}

void gfx_rect(int x, int y, int w, int h, uint32_t col)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    for (j = 0; j < h; j++) {
        uint32_t *p = g_fb + (y + j) * SW + x;
        for (i = 0; i < w; i++) p[i] = col;
    }
}

void gfx_rect_blend(int x, int y, int w, int h, uint32_t col, int alpha)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    float t = alpha / 256.0f;
    for (j = 0; j < h; j++) {
        uint32_t *p = g_fb + (y + j) * SW + x;
        for (i = 0; i < w; i++) p[i] = col_lerp(p[i], col, t);
    }
}

void gfx_line(int x0, int y0, int x1, int y1, uint32_t col)
{
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx > 0 ? 1 : -1, sy = dy > 0 ? 1 : -1;
    dx = dx * sx; dy = dy * sy;
    int err = dx - dy;
    for (;;) {
        gfx_pset(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

static void draw_char(int x, int y, unsigned char ch, uint32_t col, int scale)
{
    if (ch < 32 || ch > 126) ch = '?';
    const unsigned char *g = font8x8[ch - 32];
    int r, c;
    for (r = 0; r < 8; r++) {
        unsigned char bits = g[r];
        if (!bits) continue;
        for (c = 0; c < 8; c++)
            if (bits & (0x80 >> c)) {
                if (scale == 1) gfx_pset(x + c, y + r, col);
                else gfx_rect(x + c * scale, y + r * scale, scale, scale, col);
            }
    }
}

int gfx_text_width(const char *s, int scale)
{
    return (int)strlen(s) * 8 * scale;
}

void gfx_text_big(int x, int y, const char *s, uint32_t col, int scale)
{
    for (; *s; s++, x += 8 * scale) draw_char(x, y, (unsigned char)*s, col, scale);
}

void gfx_text(int x, int y, const char *s, uint32_t col)
{
    gfx_text_big(x, y, s, col, 1);
}

void gfx_text_shadow(int x, int y, const char *s, uint32_t col)
{
    gfx_text_big(x + 1, y + 1, s, 0x000000, 1);
    gfx_text_big(x, y, s, col, 1);
}
