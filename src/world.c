/* City generation, ground map, static geometry, collision */
#include <math.h>
#include <string.h>
#include "world.h"

Lot g_lots[NLOTS];
unsigned char g_gmap[GN * GN];
uint32_t g_minimap[128 * 128];

typedef struct {
    V3 c[8];
    uint32_t cs, ct, alt, seed;
    unsigned char pat, detail;
} Part;

#define MAXP 14000
#define MAXS 3000
#define MAXL 1200
static Part parts[MAXP];
static int nparts;
static Rect solids[MAXS];
static int nsolids;
static V3 lamps[MAXL];
static uint32_t lampcol[MAXL];
static int nlamps;

static int cur_detail;
static uint32_t wrng;

uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x ? x : 0x12345;
    return *s;
}

float rng_f(uint32_t *s) { return (rng_next(s) & 0xffffff) / 16777216.0f; }
static float rr(float a, float b) { return a + (b - a) * rng_f(&wrng); }
static int ri(int n) { return (int)(rng_next(&wrng) % (uint32_t)n); }

static uint32_t h2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* ------------------------------------------------------------ builders */

static Part *new_part(uint32_t cs, uint32_t ct, int pat)
{
    if (nparts >= MAXP) return 0;
    Part *p = &parts[nparts++];
    p->cs = cs;
    p->ct = ct;
    p->pat = (unsigned char)pat;
    p->alt = 0x34465a;
    p->seed = rng_next(&wrng);
    p->detail = (unsigned char)cur_detail;
    return p;
}

static Part *P_box(float x0, float y0, float z0, float x1, float y1, float z1, uint32_t cs, uint32_t ct, int pat)
{
    Part *p = new_part(cs, ct, pat);
    if (!p) return 0;
    V3 c[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 },
        { x0, y1, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x0, y1, z1 },
    };
    memcpy(p->c, c, sizeof(c));
    return p;
}

/* truncated pyramid: top shrunk by inset on all sides */
static Part *P_taper(float x0, float z0, float x1, float z1, float y0, float y1, float inset, uint32_t cs, uint32_t ct)
{
    Part *p = new_part(cs, ct, PAT_FLAT);
    if (!p) return 0;
    V3 c[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 },
        { x0 + inset, y1, z0 + inset }, { x1 - inset, y1, z0 + inset },
        { x1 - inset, y1, z1 - inset }, { x0 + inset, y1, z1 - inset },
    };
    memcpy(p->c, c, sizeof(c));
    return p;
}

/* square prism rotated by ang around its center, radius r bottom / rt top */
static Part *P_rot(float cx, float cz, float r, float rt, float y0, float y1, float ang, uint32_t cs, uint32_t ct)
{
    Part *p = new_part(cs, ct, PAT_FLAT);
    if (!p) return 0;
    int i;
    for (i = 0; i < 4; i++) {
        float a = ang + i * 1.5707963f + 0.7853982f;
        float s = sinf(a), c = cosf(a);
        p->c[i] = v3(cx + s * r, y0, cz + c * r);
        p->c[i + 4] = v3(cx + s * rt, y1, cz + c * rt);
    }
    return p;
}

/* octagonal layer = two rotated prisms */
static void P_oct(float cx, float cz, float r, float rt, float y0, float y1, uint32_t cs, uint32_t ct)
{
    P_rot(cx, cz, r, rt, y0, y1, 0, cs, ct);
    P_rot(cx, cz, r, rt, y0, y1, 0.7853982f, cs, ct);
}

static void S_rect(float x0, float z0, float x1, float z1)
{
    if (nsolids >= MAXS) return;
    Rect *r = &solids[nsolids++];
    r->x0 = x0; r->z0 = z0; r->x1 = x1; r->z1 = z1;
}

static void add_lamp(V3 p, uint32_t c)
{
    if (nlamps >= MAXL) return;
    lamps[nlamps] = p;
    lampcol[nlamps++] = c;
}

/* ----------------------------------------------------- object builders */

static const uint32_t pastel[] = {
    0xe8a0b4, 0x7fcfc4, 0xf2c45e, 0xa9d68a, 0xece2cc, 0xd48c6a, 0x8fb0e2,
    0xf2a05c, 0xc6aee2, 0xe2e070, 0xf0f0f0, 0xd8c8a0, 0x9fd8e8, 0xf08080,
};
#define NPASTEL (int)(sizeof(pastel) / sizeof(pastel[0]))

static void build_neem(float x, float z, float s)
{
    cur_detail = 0;
    P_box(x - 0.25f * s, 0, z - 0.25f * s, x + 0.25f * s, 2.6f * s, z + 0.25f * s, 0x6b4a2e, 0x6b4a2e, PAT_FLAT);
    uint32_t g = (ri(3) == 0) ? 0x3f7a2c : 0x4d8a34;
    P_rot(x, z, 1.6f * s, 2.3f * s, 2.0f * s, 3.4f * s, rr(0, 1.5f), g, g);
    P_rot(x, z, 2.3f * s, 0.9f * s, 3.4f * s, 5.0f * s, rr(0, 1.5f), g, col_scale(g, 1.15f));
    S_rect(x - 0.4f, z - 0.4f, x + 0.4f, z + 0.4f);
}

static void build_gulmohar(float x, float z)
{
    cur_detail = 0;
    P_box(x - 0.2f, 0, z - 0.2f, x + 0.2f, 2.8f, z + 0.2f, 0x5e4430, 0x5e4430, PAT_FLAT);
    P_rot(x, z, 1.4f, 2.2f, 2.6f, 3.6f, rr(0, 1.5f), 0x4f8a30, 0x4f8a30);
    P_rot(x, z, 2.2f, 1.0f, 3.6f, 4.6f, rr(0, 1.5f), 0xe0442a, 0xf05a30);  /* red flowers */
    S_rect(x - 0.35f, z - 0.35f, x + 0.35f, z + 0.35f);
}

static void build_palm(float x, float z)
{
    cur_detail = 0;
    float h = rr(6.5f, 9.0f);
    float lx = rr(-0.6f, 0.6f), lz = rr(-0.6f, 0.6f);
    Part *p = new_part(0x8a6a44, 0x8a6a44, PAT_FLAT);
    if (p) {
        float r = 0.22f, rt = 0.16f;
        V3 c[8] = {
            { x - r, 0, z - r }, { x + r, 0, z - r }, { x + r, 0, z + r }, { x - r, 0, z + r },
            { x + lx - rt, h, z + lz - rt }, { x + lx + rt, h, z + lz - rt },
            { x + lx + rt, h, z + lz + rt }, { x + lx - rt, h, z + lz + rt },
        };
        memcpy(p->c, c, sizeof(c));
    }
    /* fronds: drooping flattened prisms */
    int i;
    float tx = x + lx, tz = z + lz;
    float a0 = rr(0, 1.0f);
    for (i = 0; i < 6; i++) {
        float a = a0 + i * 1.0472f;
        float dx = sinf(a), dz = cosf(a);
        float px = -dz * 0.45f, pz = dx * 0.45f;
        p = new_part(0x3f8f3a, 0x4fa040, PAT_FLAT);
        if (!p) break;
        V3 c[8] = {
            { tx - px, h - 0.1f, tz - pz }, { tx + px, h - 0.1f, tz + pz },
            { tx + dx * 3.2f + px * 0.3f, h - 1.6f, tz + dz * 3.2f + pz * 0.3f },
            { tx + dx * 3.2f - px * 0.3f, h - 1.6f, tz + dz * 3.2f - pz * 0.3f },
            { tx - px, h + 0.05f, tz - pz }, { tx + px, h + 0.05f, tz + pz },
            { tx + dx * 3.2f + px * 0.3f, h - 1.5f, tz + dz * 3.2f + pz * 0.3f },
            { tx + dx * 3.2f - px * 0.3f, h - 1.5f, tz + dz * 3.2f - pz * 0.3f },
        };
        memcpy(p->c, c, sizeof(c));
    }
    S_rect(x - 0.35f, z - 0.35f, x + 0.35f, z + 0.35f);
}

static void build_person_static(float x, float z, uint32_t cloth)
{
    cur_detail = 1;
    P_box(x - 0.18f, 0, z - 0.12f, x + 0.18f, 0.85f, z + 0.12f, 0x303040, 0x303040, PAT_FLAT);
    P_box(x - 0.22f, 0.85f, z - 0.14f, x + 0.22f, 1.45f, z + 0.14f, cloth, cloth, PAT_FLAT);
    P_box(x - 0.11f, 1.45f, z - 0.11f, x + 0.11f, 1.7f, z + 0.11f, 0x9a6a48, 0x202020, PAT_FLAT);
    cur_detail = 0;
}

static void build_lamp(float x, float z, float dx, float dz)
{
    cur_detail = 1;
    P_box(x - 0.08f, 0, z - 0.08f, x + 0.08f, 6.0f, z + 0.08f, 0x606468, 0x606468, PAT_FLAT);
    float ax = x + dx * 1.4f, az = z + dz * 1.4f;
    P_box(fminf(x, ax) - 0.06f, 5.9f, fminf(z, az) - 0.06f, fmaxf(x, ax) + 0.06f, 6.0f, fmaxf(z, az) + 0.06f,
          0x606468, 0x606468, PAT_FLAT);
    P_box(ax - 0.2f, 5.75f, az - 0.2f, ax + 0.2f, 5.9f, az + 0.2f, 0xfff0c0, 0x606468, PAT_FLAT);
    add_lamp(v3(ax, 5.7f, az), 0x806838);
    S_rect(x - 0.15f, z - 0.15f, x + 0.15f, z + 0.15f);
    cur_detail = 0;
}

static void build_building(float x0, float z0, float x1, float z1)
{
    int floors = 1 + ri(6) + (ri(4) == 0 ? ri(5) : 0);
    float h = 3.4f + floors * 3.2f;
    uint32_t col = pastel[ri(NPASTEL)];
    if (ri(3) == 0) col = col_scale(col, 0.82f);   /* weathered */
    cur_detail = 0;
    Part *p = P_box(x0, 0, z0, x1, h, z1, col, 0x8e8c86, PAT_SHOPS);
    if (p) p->alt = (ri(3) == 0) ? 0x3f6a48 : 0x34465a;
    S_rect(x0, z0, x1, z1);

    /* parapet */
    cur_detail = 1;
    uint32_t pc = col_scale(col, 0.9f);
    P_box(x0, h, z0, x1, h + 0.7f, z0 + 0.25f, pc, pc, PAT_FLAT);
    P_box(x0, h, z1 - 0.25f, x1, h + 0.7f, z1, pc, pc, PAT_FLAT);
    /* black water tank, iconic */
    if (ri(3) != 0) {
        float tx = rr(x0 + 1.5f, x1 - 2.5f), tz = rr(z0 + 1.5f, z1 - 2.5f);
        P_box(tx - 0.3f, h, tz - 0.3f, tx + 1.3f, h + 0.5f, tz + 1.3f, 0x707070, 0x707070, PAT_FLAT);
        P_rot(tx + 0.5f, tz + 0.5f, 0.75f, 0.75f, h + 0.5f, h + 2.0f, 0, 0x1c1c1c, 0x262626);
        P_rot(tx + 0.5f, tz + 0.5f, 0.75f, 0.75f, h + 0.5f, h + 2.0f, 0.785f, 0x1c1c1c, 0x262626);
    }
    /* rooftop billboard */
    if (ri(5) == 0 && floors >= 3) {
        float bx = (x0 + x1) * 0.5f - 3.0f;
        float bz = z0 + 0.6f;
        P_box(bx + 0.5f, h, bz, bx + 0.7f, h + 2.0f, bz + 0.2f, 0x505050, 0x505050, PAT_FLAT);
        P_box(bx + 5.3f, h, bz, bx + 5.5f, h + 2.0f, bz + 0.2f, 0x505050, 0x505050, PAT_FLAT);
        Part *b = P_box(bx, h + 2.0f, bz - 0.1f, bx + 6.0f, h + 6.0f, bz, pastel[ri(NPASTEL)], 0x505050, PAT_POSTER);
        if (b) b->alt = pastel[ri(NPASTEL)];
    }
    /* colourful shop awning on one side */
    if (ri(2) == 0 && (x1 - x0) > 6) {
        float ax0 = x0 + 1.0f, ax1 = x1 - 1.0f;
        uint32_t ac = (ri(2) == 0) ? 0xd83a3a : 0x2f7ad8;
        Part *a = new_part(ac, ac, PAT_STRIPES);
        if (a) {
            V3 c[8] = {
                { ax0, 2.4f, z0 - 1.4f }, { ax1, 2.4f, z0 - 1.4f }, { ax1, 2.5f, z0 - 1.4f }, { ax0, 2.5f, z0 - 1.4f },
                { ax0, 3.1f, z0 }, { ax1, 3.1f, z0 }, { ax1, 3.2f, z0 }, { ax0, 3.2f, z0 },
            };
            /* reorder so that faces are sensible: bottom ring = low edge, top ring = wall edge */
            V3 d[8] = { c[0], c[1], c[5], c[4], c[3], c[2], c[6], c[7] };
            memcpy(a->c, d, sizeof(d));
            a->alt = 0xf4f0e0;
        }
    }
    cur_detail = 0;
}

static void build_lot_buildings(Lot *L)
{
    float X = L->x0, Z = L->z0;
    float m0 = 3.2f, m1 = 32.8f;
    int kind = ri(10);
    if (kind < 2) {
        build_building(X + m0, Z + m0, X + m1, Z + m1);
    } else if (kind < 5) {
        if (ri(2)) {
            build_building(X + m0, Z + m0, X + 17.4f, Z + m1);
            build_building(X + 18.6f, Z + m0, X + m1, Z + m1);
        } else {
            build_building(X + m0, Z + m0, X + m1, Z + 17.4f);
            build_building(X + m0, Z + 18.6f, X + m1, Z + m1);
        }
    } else {
        build_building(X + m0, Z + m0, X + 17.4f, Z + 17.4f);
        build_building(X + 18.6f, Z + m0, X + m1, Z + 17.4f);
        build_building(X + m0, Z + 18.6f, X + 17.4f, Z + m1);
        if (ri(4) == 0) {
            /* small chai stall corner */
            float cx = X + 25.5f, cz = Z + 25.5f;
            P_box(cx - 2, 0, cz - 1.5f, cx + 2, 1.0f, cz + 1.5f, 0x8a5a30, 0x8a5a30, PAT_FLAT);
            P_box(cx - 2.4f, 2.3f, cz - 1.9f, cx + 2.4f, 2.45f, cz + 1.9f, 0x2a8a3a, 0x2a8a3a, PAT_FLAT);
            P_box(cx - 2.2f, 0, cz - 1.7f, cx - 2.05f, 2.3f, cz - 1.55f, 0x705030, 0x705030, PAT_FLAT);
            P_box(cx + 2.05f, 0, cz - 1.7f, cx + 2.2f, 2.3f, cz - 1.55f, 0x705030, 0x705030, PAT_FLAT);
            build_person_static(cx, cz + 2.2f, 0xe0e0d0);
            build_person_static(cx + 1.2f, cz + 2.6f, 0x3050a0);
            S_rect(cx - 2.2f, cz - 1.7f, cx + 2.2f, cz + 1.7f);
        } else {
            build_building(X + 18.6f, Z + 18.6f, X + m1, Z + m1);
        }
    }
    /* sidewalk trees */
    int s;
    for (s = 0; s < 4; s++) {
        if (ri(3) != 0) continue;
        float t = rr(8, 28);
        float px, pz;
        switch (s) {
        case 0: px = X + t; pz = Z + 1.5f; break;
        case 1: px = X + t; pz = Z + 34.5f; break;
        case 2: px = X + 1.5f; pz = Z + t; break;
        default: px = X + 34.5f; pz = Z + t; break;
        }
        if (ri(2)) build_gulmohar(px, pz); else build_neem(px, pz, 0.8f);
    }
}

static void build_park(Lot *L, int trees)
{
    int i;
    for (i = 0; i < trees; i++) {
        float x = L->x0 + rr(4, 32), z = L->z0 + rr(4, 32);
        if (fabsf(x - L->x0 - 18) < 3 || fabsf(z - L->z0 - 18) < 3) continue;  /* keep paths clear */
        if (ri(3) == 0) build_palm(x, z); else build_neem(x, z, rr(0.9f, 1.4f));
    }
    /* benches */
    cur_detail = 1;
    P_box(L->x0 + 14, 0.4f, L->z0 + 15.5f, L->x0 + 16.5f, 0.55f, L->z0 + 16.1f, 0x8a6a40, 0x8a6a40, PAT_FLAT);
    P_box(L->x0 + 20, 0.4f, L->z0 + 20.0f, L->x0 + 22.5f, 0.55f, L->z0 + 20.6f, 0x8a6a40, 0x8a6a40, PAT_FLAT);
    build_person_static(L->x0 + 15, L->z0 + 14.8f, 0xd04080);
    cur_detail = 0;
}

static void build_temple(Lot *L)
{
    float cx = L->x0 + 18, cz = L->z0 + 21;
    /* gopuram: stacked shrinking tiers */
    float w = 9.0f, d = 6.0f, y = 0;
    int i;
    P_box(cx - w, 0, cz - d, cx + w, 1.0f, cz + d, 0xd8c8a8, 0xd8c8a8, PAT_FLAT);
    y = 1.0f;
    P_box(cx - 7, y, cz - 4.5f, cx + 7, y + 6, cz + 4.5f, 0xe8b060, 0xe8b060, PAT_FLAT);
    y += 6;
    w = 7; d = 4.5f;
    static const uint32_t tier[] = { 0xf08a3a, 0xe8c050, 0xd85a3a, 0x58a8d8, 0xe8c050, 0xf08a3a, 0x7cc070, 0xd85a3a };
    for (i = 0; i < 8; i++) {
        float nw = w - 0.75f, nd = d - 0.38f;
        Part *p = new_part(tier[i], tier[i], PAT_FLAT);
        if (p) {
            V3 c[8] = {
                { cx - w, y, cz - d }, { cx + w, y, cz - d }, { cx + w, y, cz + d }, { cx - w, y, cz + d },
                { cx - nw, y + 2.2f, cz - nd }, { cx + nw, y + 2.2f, cz - nd },
                { cx + nw, y + 2.2f, cz + nd }, { cx - nw, y + 2.2f, cz + nd },
            };
            memcpy(p->c, c, sizeof(c));
        }
        w = nw; d = nd; y += 2.2f;
    }
    /* barrel roof + golden kalash */
    P_box(cx - w, y, cz - 1.2f, cx + w, y + 1.6f, cz + 1.2f, 0xe8c050, 0xf0a040, PAT_FLAT);
    for (i = -2; i <= 2; i++)
        P_rot(cx + i * (w / 2.5f), cz, 0.35f, 0.05f, y + 1.6f, y + 2.8f, 0, 0xffd040, 0xffd040);
    /* entrance arch (dark) */
    P_box(cx - 1.6f, 1.0f, cz - 4.6f, cx + 1.6f, 5.0f, cz - 4.5f, 0x302018, 0x302018, PAT_FLAT);
    S_rect(cx - 9, cz - 6, cx + 9, cz + 6);
    /* bells / flags */
    Part *f = P_box(cx + 7.5f, 1, cz - 6.5f, cx + 7.65f, 12, cz - 6.35f, 0x9a9a9a, 0x9a9a9a, PAT_FLAT);
    (void)f;
    P_box(cx + 7.65f, 10.6f, cz - 6.45f, cx + 9.6f, 11.9f, cz - 6.4f, 0xff8020, 0xff8020, PAT_FLAT);
    /* devotees + flower sellers */
    build_person_static(cx - 4, cz - 8.5f, 0xff9a20);
    build_person_static(cx + 3, cz - 9.5f, 0xe0e0e0);
    build_person_static(cx - 1, cz - 10.5f, 0xd02060);
    cur_detail = 1;
    P_box(L->x0 + 3, 0, L->z0 + 3, L->x0 + 6, 0.9f, L->z0 + 5, 0x8a5a30, 0xffb020, PAT_FLAT);
    P_box(L->x0 + 30, 0, L->z0 + 3, L->x0 + 33, 0.9f, L->z0 + 5, 0x8a5a30, 0xff5050, PAT_FLAT);
    cur_detail = 0;
    S_rect(L->x0 + 3, L->z0 + 3, L->x0 + 6, L->z0 + 5);
    S_rect(L->x0 + 30, L->z0 + 3, L->x0 + 33, L->z0 + 5);
    build_neem(L->x0 + 4, L->z0 + 31, 1.3f);
    build_neem(L->x0 + 32, L->z0 + 31, 1.2f);
}

static void build_gate(Lot *L)
{
    float cx = L->x0 + 18, cz = L->z0 + 18;
    uint32_t st = 0xd8c09a, st2 = 0xc8ae88;
    /* two massive piers with an arch opening wide enough to drive through */
    P_box(cx - 9, 0, cz - 2.5f, cx - 3.5f, 15, cz + 2.5f, st, st, PAT_FLAT);
    P_box(cx + 3.5f, 0, cz - 2.5f, cx + 9, 15, cz + 2.5f, st, st, PAT_FLAT);
    P_box(cx - 9, 15, cz - 2.5f, cx + 9, 19, cz + 2.5f, st2, st, PAT_FLAT);
    P_box(cx - 7.5f, 19, cz - 2.0f, cx + 7.5f, 21, cz + 2.0f, st, st2, PAT_FLAT);
    P_box(cx - 5.5f, 21, cz - 1.6f, cx + 5.5f, 22.5f, cz + 1.6f, st2, st2, PAT_FLAT);
    P_oct(cx, cz, 1.6f, 0.9f, 22.5f, 24.0f, 0xb8a070, 0xb8a070);
    /* arch head */
    P_box(cx - 3.5f, 12.5f, cz - 2.5f, cx + 3.5f, 15, cz + 2.5f, st2, st2, PAT_FLAT);
    S_rect(cx - 9, cz - 2.5f, cx - 3.5f, cz + 2.5f);
    S_rect(cx + 3.5f, cz - 2.5f, cx + 9, cz + 2.5f);
    /* flame canopy */
    P_box(cx - 1, 0, cz - 9, cx + 1, 0.6f, cz - 7, 0xa0a0a0, 0xa0a0a0, PAT_FLAT);
    add_lamp(v3(cx, 1.0f, cz - 8), 0xff8020);
    int i;
    for (i = 0; i < 4; i++) build_neem(L->x0 + 4 + (i & 1) * 28, L->z0 + 4 + (i >> 1) * 28, 1.1f);
    build_person_static(cx + 5, cz - 6, 0x40a0e0);
    build_person_static(cx - 6, cz + 6, 0xe04040);
}

static void build_station(Lot *L)
{
    float x0 = L->x0 + 3.2f, x1 = L->x0 + 32.8f, z0 = L->z0 + 10, z1 = L->z0 + 32;
    uint32_t sand = 0xdcb27c, maroon = 0x8a3a2a;
    Part *p = P_box(x0, 0, z0, x1, 12, z1, sand, 0x7a5040, PAT_WINDOWS);
    if (p) p->alt = 0x4a2a20;
    S_rect(x0, z0, x1, z1);
    P_box(x0 - 0.3f, 12, z0 - 0.3f, x1 + 0.3f, 13, z1 + 0.3f, maroon, maroon, PAT_FLAT);
    /* central tower + dome */
    float cx = (x0 + x1) * 0.5f, cz = z0 + 6;
    P_box(cx - 4, 0, z0 - 1.5f, cx + 4, 20, cz + 2, sand, sand, PAT_WINDOWS);
    P_box(cx - 4.3f, 20, z0 - 1.8f, cx + 4.3f, 21, cz + 2.3f, maroon, maroon, PAT_FLAT);
    float dz = (z0 - 1.5f + cz + 2) * 0.5f;
    P_oct(cx, dz, 3.6f, 4.0f, 21, 23, 0x5a8a6a, 0x5a8a6a);
    P_oct(cx, dz, 4.0f, 3.2f, 23, 25, 0x5a8a6a, 0x5a8a6a);
    P_oct(cx, dz, 3.2f, 1.6f, 25, 27, 0x5a8a6a, 0x5a8a6a);
    P_oct(cx, dz, 1.6f, 0.2f, 27, 28.5f, 0x5a8a6a, 0xc8a040);
    /* clock face */
    P_box(cx - 1.5f, 15, z0 - 1.6f, cx + 1.5f, 18, z0 - 1.5f, 0xf4f0e0, 0xf4f0e0, PAT_FLAT);
    /* corner turrets */
    P_oct(x0 + 1.5f, z0 + 1.5f, 1.4f, 1.4f, 12, 16, sand, sand);
    P_oct(x1 - 1.5f, z0 + 1.5f, 1.4f, 1.4f, 12, 16, sand, sand);
    P_oct(x0 + 1.5f, z0 + 1.5f, 1.4f, 0.1f, 16, 18, maroon, maroon);
    P_oct(x1 - 1.5f, z0 + 1.5f, 1.4f, 0.1f, 16, 18, maroon, maroon);
    /* coolies & travellers */
    build_person_static(cx - 6, z0 - 3, 0xd02020);
    build_person_static(cx + 5, z0 - 4, 0xe0e0e0);
    build_person_static(cx + 8, z0 - 2.5f, 0x2050c0);
    build_person_static(cx - 10, z0 - 4.5f, 0xf0a020);
}

static void build_palace(Lot *L)
{
    float cx = L->x0 + 18, cz = L->z0 + 23;
    uint32_t wh = 0xf2f0ea, wh2 = 0xe4e0d6;
    P_box(cx - 12, 0, cz - 9, cx + 12, 1.4f, cz + 9, wh2, wh, PAT_FLAT);
    S_rect(cx - 12, cz - 9, cx + 12, cz + 9);
    P_box(cx - 7, 1.4f, cz - 6, cx + 7, 11, cz + 6, wh, wh2, PAT_FLAT);
    /* arched recess */
    P_box(cx - 2.2f, 1.4f, cz - 6.1f, cx + 2.2f, 8, cz - 6.0f, 0xb8b4a8, 0xb8b4a8, PAT_FLAT);
    /* onion dome */
    static const float rad[] = { 4.0f, 5.0f, 5.6f, 5.7f, 5.3f, 4.4f, 3.0f, 1.6f, 0.5f, 0.1f };
    int i;
    float y = 11;
    for (i = 0; i + 1 < 10; i++) {
        float h = (i < 8) ? 1.4f : 1.0f;
        P_oct(cx, cz, rad[i], rad[i + 1], y, y + h, wh, wh);
        y += h;
    }
    P_box(cx - 0.08f, y, cz - 0.08f, cx + 0.08f, y + 1.6f, cz + 0.08f, 0xd8b040, 0xd8b040, PAT_FLAT);
    /* small domes */
    for (i = 0; i < 4; i++) {
        float sx = cx + ((i & 1) ? 5 : -5), sz = cz + ((i & 2) ? 4 : -4);
        P_oct(sx, sz, 1.2f, 1.4f, 11, 12, wh, wh);
        P_oct(sx, sz, 1.4f, 0.1f, 12, 13.8f, wh, wh);
    }
    /* minarets */
    for (i = 0; i < 4; i++) {
        float mx = cx + ((i & 1) ? 11 : -11), mz = cz + ((i & 2) ? 8 : -8);
        P_oct(mx, mz, 0.8f, 0.6f, 1.4f, 15, wh, wh);
        P_oct(mx, mz, 1.0f, 1.0f, 15, 15.4f, wh2, wh2);
        P_oct(mx, mz, 0.9f, 0.1f, 15.4f, 17, wh, wh);
    }
    for (i = 0; i < 3; i++) build_palm(L->x0 + 4, L->z0 + 3 + i * 6);
    for (i = 0; i < 3; i++) build_palm(L->x0 + 32, L->z0 + 3 + i * 6);
    build_person_static(cx - 3, L->z0 + 10, 0xf0d040);
    build_person_static(cx + 4, L->z0 + 8, 0xe06090);
}

static void build_market(Lot *L)
{
    static const uint32_t aw[] = { 0xd83030, 0x2f7ad8, 0xf0b020, 0x30a050, 0xe05090, 0xf07020 };
    static const uint32_t goods[] = { 0xff8a20, 0x60c030, 0xe02020, 0xf0e040, 0x9040c0, 0xa06030 };
    int r, c;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) {
            if (r == 1 && c == 1) continue;   /* central clearing */
            float x = L->x0 + 5 + c * 11.5f, z = L->z0 + 5 + r * 11.5f;
            float w = 3.2f, d = 2.0f;
            cur_detail = 0;
            P_box(x - w, 0, z - d, x + w, 0.9f, z + d, 0x7a5030, 0x7a5030, PAT_FLAT);
            /* goods piles */
            int g;
            cur_detail = 1;
            for (g = 0; g < 3; g++) {
                uint32_t gc = goods[ri(6)];
                P_rot(x - 2 + g * 2, z, 0.8f, 0.2f, 0.9f, 1.4f, 0.3f, gc, gc);
            }
            /* poles + awning */
            P_box(x - w, 0, z - d - 0.1f, x - w + 0.12f, 2.6f, z - d + 0.02f, 0x705030, 0x705030, PAT_FLAT);
            P_box(x + w - 0.12f, 0, z - d - 0.1f, x + w, 2.6f, z - d + 0.02f, 0x705030, 0x705030, PAT_FLAT);
            cur_detail = 0;
            uint32_t ac = aw[ri(6)];
            Part *a = new_part(ac, ac, PAT_STRIPES);
            if (a) {
                V3 q[8] = {
                    { x - w - 0.4f, 2.5f, z - d - 1.0f }, { x + w + 0.4f, 2.5f, z - d - 1.0f },
                    { x + w + 0.4f, 3.3f, z + d + 0.3f }, { x - w - 0.4f, 3.3f, z + d + 0.3f },
                    { x - w - 0.4f, 2.6f, z - d - 1.0f }, { x + w + 0.4f, 2.6f, z - d - 1.0f },
                    { x + w + 0.4f, 3.4f, z + d + 0.3f }, { x - w - 0.4f, 3.4f, z + d + 0.3f },
                };
                memcpy(a->c, q, sizeof(q));
                a->alt = 0xf4f0e0;
            }
            S_rect(x - w, z - d, x + w, z + d);
            build_person_static(x + rr(-2, 2), z + d + 0.9f, pastel[ri(NPASTEL)]);
            add_lamp(v3(x, 2.4f, z - d - 0.6f), 0x705020);
        }
}

static void build_pump(Lot *L)
{
    float cx = L->x0 + 18, cz = L->z0 + 16;
    uint32_t green = 0x1f9a4a, white = 0xf0f0f0;
    int i;
    for (i = 0; i < 4; i++) {
        float px = cx + ((i & 1) ? 7 : -7), pz = cz + ((i & 2) ? 5 : -5);
        P_box(px - 0.3f, 0, pz - 0.3f, px + 0.3f, 5.5f, pz + 0.3f, white, white, PAT_FLAT);
        S_rect(px - 0.3f, pz - 0.3f, px + 0.3f, pz + 0.3f);
    }
    P_box(cx - 9, 5.5f, cz - 7, cx + 9, 6.5f, cz + 7, green, white, PAT_FLAT);
    P_box(cx - 9.05f, 5.8f, cz - 7.05f, cx + 9.05f, 6.2f, cz + 7.05f, 0xf8d020, 0xf8d020, PAT_FLAT);
    /* dispensers */
    for (i = -1; i <= 1; i += 2) {
        P_box(cx + i * 2.5f - 0.5f, 0, cz - 0.4f, cx + i * 2.5f + 0.5f, 1.8f, cz + 0.4f, white, green, PAT_FLAT);
        S_rect(cx + i * 2.5f - 0.5f, cz - 0.4f, cx + i * 2.5f + 0.5f, cz + 0.4f);
    }
    /* office kiosk */
    P_box(L->x0 + 26, 0, L->z0 + 27, L->x0 + 33, 3.5f, L->z0 + 33, white, green, PAT_WINDOWS);
    S_rect(L->x0 + 26, L->z0 + 27, L->x0 + 33, L->z0 + 33);
    /* tall sign */
    P_box(L->x0 + 3, 0, L->z0 + 3, L->x0 + 3.3f, 7, L->z0 + 3.3f, 0x808080, 0x808080, PAT_FLAT);
    P_box(L->x0 + 1.8f, 7, L->z0 + 3.05f, L->x0 + 4.5f, 9.5f, L->z0 + 3.25f, green, green, PAT_FLAT);
    add_lamp(v3(cx - 4, 5.3f, cz), 0x709878);
    add_lamp(v3(cx + 4, 5.3f, cz), 0x709878);
    build_person_static(cx + 4, cz + 1.2f, 0x2a6a3a);
}

static void build_garage(Lot *L)
{
    float x0 = L->x0 + 6, x1 = L->x0 + 30, z0 = L->z0 + 8, z1 = L->z0 + 30;
    uint32_t wall = 0x6a7a8a, roof = 0x7e8f9c;
    P_box(x0, 0, z1 - 0.4f, x1, 5, z1, wall, wall, PAT_FLAT);
    P_box(x0, 0, z0, x0 + 0.4f, 5, z1, wall, wall, PAT_FLAT);
    P_box(x1 - 0.4f, 0, z0, x1, 5, z1, wall, wall, PAT_FLAT);
    Part *r = new_part(roof, roof, PAT_STRIPES);
    if (r) {
        V3 c[8] = {
            { x0 - 0.5f, 5, z0 - 1 }, { x1 + 0.5f, 5, z0 - 1 }, { x1 + 0.5f, 5.8f, z1 + 0.3f }, { x0 - 0.5f, 5.8f, z1 + 0.3f },
            { x0 - 0.5f, 5.15f, z0 - 1 }, { x1 + 0.5f, 5.15f, z0 - 1 }, { x1 + 0.5f, 5.95f, z1 + 0.3f }, { x0 - 0.5f, 5.95f, z1 + 0.3f },
        };
        memcpy(r->c, c, sizeof(c));
        r->alt = 0x6c7c88;
    }
    S_rect(x0, z1 - 0.4f, x1, z1);
    S_rect(x0, z0, x0 + 0.4f, z1);
    S_rect(x1 - 0.4f, z0, x1, z1);
    /* signboard */
    P_box(x0 + 4, 5.9f, z0 - 1, x1 - 4, 7.6f, z0 - 0.8f, 0xf0c020, 0xf0c020, PAT_FLAT);
    P_box(x0 + 5, 6.3f, z0 - 1.05f, x1 - 5, 7.2f, z0 - 1.0f, 0xc02020, 0xc02020, PAT_FLAT);
    /* tyre stacks + oil drums */
    cur_detail = 1;
    int i;
    for (i = 0; i < 3; i++) P_oct(x0 + 2, z1 - 2 - i * 1.8f, 0.6f, 0.6f, 0, 1.6f, 0x1a1a1a, 0x2a2a2a);
    for (i = 0; i < 2; i++) P_oct(x1 - 2, z1 - 2 - i * 1.4f, 0.45f, 0.45f, 0, 1.0f, 0x2050b0, 0x303030);
    P_box(x0 + 8, 0, z1 - 2, x1 - 8, 1.0f, z1 - 0.4f, 0x7a5a3a, 0x7a5a3a, PAT_FLAT);
    cur_detail = 0;
    build_person_static(x0 + 10, z1 - 3, 0x3a3a5a);
    add_lamp(v3((x0 + x1) * 0.5f, 4.8f, (z0 + z1) * 0.5f), 0x8090a0);
}

static void build_cricket(Lot *L)
{
    float cx = L->x0 + 18, cz = L->z0 + 18;
    cur_detail = 1;
    int i;
    for (i = -1; i <= 1; i++) {
        P_box(cx + i * 0.15f - 0.03f, 0, cz - 10.03f, cx + i * 0.15f + 0.03f, 0.7f, cz - 9.97f, 0xf0e0b0, 0xf0e0b0, PAT_FLAT);
        P_box(cx + i * 0.15f - 0.03f, 0, cz + 9.97f, cx + i * 0.15f + 0.03f, 0.7f, cz + 10.03f, 0xf0e0b0, 0xf0e0b0, PAT_FLAT);
    }
    cur_detail = 0;
    build_person_static(cx, cz - 9.0f, 0xf0f0f0);
    build_person_static(cx + 0.4f, cz + 7.0f, 0x2050d0);
    build_person_static(cx - 8, cz + 2, 0xf0f0f0);
    build_person_static(cx + 9, cz - 4, 0x2050d0);
    build_person_static(cx + 3, cz + 12, 0xf0f0f0);
    for (i = 0; i < 4; i++) build_neem(L->x0 + 2.5f + (i & 1) * 31, L->z0 + 2.5f + (i >> 1) * 31, 1.0f);
}

static void build_lake(Lot *L)
{
    int i;
    for (i = 0; i < 6; i++) {
        float a = i * 1.047f + 0.3f;
        build_palm(L->x0 + 18 + sinf(a) * 16.5f, L->z0 + 18 + cosf(a) * 16.5f);
    }
    /* small boat */
    P_box(L->x0 + 14, -0.1f, L->z0 + 16, L->x0 + 18, 0.5f, L->z0 + 17.6f, 0xe04040, 0x6a4a2a, PAT_FLAT);
    /* water is solid (approx) */
    S_rect(L->x0 + 6, L->z0 + 6, L->x0 + 30, L->z0 + 30);
}

static void build_promenade(Lot *L, int j)
{
    float z0 = j * CELL;
    int i;
    for (i = 0; i < 3; i++) build_palm(CITY + 13.0f, z0 + 8 + i * 16 + rr(-2, 2));
    /* sea wall / railing segments */
    cur_detail = 1;
    P_box(CITY + 15.0f, 0, z0, CITY + 15.3f, 0.9f, z0 + CELL, 0xd0d0c8, 0xe0e0d8, PAT_FLAT);
    cur_detail = 0;
    /* bhel-puri cart */
    if (j % 3 == 1) {
        float cz = z0 + 24;
        P_box(CITY + 18, 0.3f, cz - 1.2f, CITY + 19.6f, 1.2f, cz + 1.2f, 0xe8d040, 0xc03030, PAT_FLAT);
        P_box(CITY + 18.6f, 1.2f, cz - 0.2f, CITY + 19.0f, 2.6f, cz + 0.2f, 0x804020, 0x804020, PAT_FLAT);
        P_box(CITY + 17.8f, 2.6f, cz - 1.5f, CITY + 19.8f, 2.7f, cz + 1.5f, 0xf07020, 0xf07020, PAT_FLAT);
        build_person_static(CITY + 20.5f, cz, 0xe0e0e0);
        build_person_static(CITY + 21.5f, cz + 2, 0xe03080);
        S_rect(CITY + 18, cz - 1.2f, CITY + 19.6f, cz + 1.2f);
        add_lamp(v3(CITY + 18.8f, 2.4f, cz), 0x806020);
    }
    /* fishing boat on the water */
    if (j % 2 == 0) {
        float bx = SEA_X + 14 + rr(0, 20), bz = z0 + rr(8, 40);
        static const uint32_t hull[] = { 0x2a70c0, 0xd03030, 0x30a050, 0xf0b020 };
        uint32_t hc = hull[ri(4)];
        P_taper(bx - 1.4f, bz - 4, bx + 1.4f, bz + 4, -0.3f, 0.9f, -0.3f, hc, 0x6a4a2a);
        P_box(bx - 0.06f, 0.9f, bz - 0.06f, bx + 0.06f, 5, bz + 0.06f, 0x6a4a2a, 0x6a4a2a, PAT_FLAT);
        Part *s = P_box(bx - 0.05f, 1.6f, bz - 0.1f, bx + 0.05f, 4.6f, bz + 2.6f, 0xf0e8d0, 0xf0e8d0, PAT_FLAT);
        (void)s;
    }
    /* lamps along the promenade (the "Queen's Necklace") */
    for (i = 0; i < 3; i++) {
        float lz = z0 + 4 + i * 16;
        cur_detail = 1;
        P_box(CITY + 14.6f, 0, lz - 0.08f, CITY + 14.76f, 6, lz + 0.08f, 0x606468, 0x606468, PAT_FLAT);
        P_box(CITY + 14.4f, 5.8f, lz - 0.2f, CITY + 15.0f, 6.0f, lz + 0.2f, 0xfff0c0, 0x606468, PAT_FLAT);
        cur_detail = 0;
        add_lamp(v3(CITY + 14.7f, 5.6f, lz), 0x907040);
    }
    (void)L;
}

/* ------------------------------------------------------------- ground */

static int lot_type_at_block(int bi, int bj)
{
    if (bi < 0 || bj < 0 || bi >= NB || bj >= NB) return -1;
    return g_lots[bj * NB + bi].type;
}

static int lot_material(int type, float lx, float lz, int x2, int z2)
{
    int v = (h2(x2 >> 2, z2 >> 2) & 1);
    switch (type) {
    case L_PARK: case L_GATE:
        if (type == L_GATE && fabsf(lx - 18) < 4 && lz > 2.5f && lz < 33.5f) return M_PAVE + v;
        if (fabsf(lx - 18) < 1.4f || fabsf(lz - 18) < 1.4f) return M_DIRT + v;
        return M_GRASS + v;
    case L_TEMPLE: case L_STATION:
        return ((x2 >> 2) + (z2 >> 2)) & 1 ? M_PAVE : M_PAVE2;
    case L_PALACE:
        if (lx > 16.5f && lx < 19.5f && lz > 3 && lz < 13) return M_POOL;
        if (lz < 14 && (lx < 8 || lx > 28)) return M_GRASS + v;
        return M_MARBLE;
    case L_MARKET: return M_RED + v;
    case L_PUMP: return M_CONC;
    case L_GARAGE: return (h2(x2, z2) % 7 == 0) ? M_OIL : M_CONC;
    case L_CRICKET:
        if (fabsf(lx - 18) < 1.5f && fabsf(lz - 18) < 10.5f) return M_PITCH;
        return M_GRASS + (((x2 >> 3) + (z2 >> 3)) & 1);
    case L_LAKE: {
        float dx = (lx - 18) / 13.5f, dz = (lz - 18) / 13.5f;
        float d = dx * dx + dz * dz;
        if (d < 1) return M_WATER + v;
        if (d < 1.15f) return M_SAND;
        return M_GRASS + v;
    }
    default:
        return M_DIRT + v;
    }
}

static int base_material(float x, float z, int x2, int z2)
{
    int v = h2(x2 >> 2, z2 >> 2) & 1;
    if (x >= SEA_X) return M_WATER + (h2(x2 >> 3, z2 >> 1) & 1);
    if (x >= BEACH_X) return M_SAND + v;
    if (x >= CITY) {
        if (z < -20 || z > CITY + 20) return M_FIELD + v;
        return ((x2 >> 2) + (z2 >> 2)) & 1 ? M_PROM : M_PROM2;
    }
    if (x < 0 || z < 0 || z >= CITY) return M_FIELD + (h2(x2 >> 4, z2 >> 4) & 1);

    int bi = (int)(x / CELL), bj = (int)(z / CELL);
    float gx = x - bi * CELL, gz = z - bj * CELL;
    int rx = gx < ROADW, rz = gz < ROADW;
    if (rx || rz) {
        int m = M_ROAD + (h2(x2 >> 3, z2 >> 3) % 5 == 0);
        if (rx && rz) return m;
        if (rx) {
            if (fabsf(gx - 6) < 0.2f && fmodf(gz, 6.0f) < 3.0f) return M_LANE;
            if ((gz < ROADW + 3 || gz > CELL - 3) && gx > 1.2f && gx < 10.8f && fmodf(gx, 1.6f) < 0.8f) return M_LANE;
        } else {
            if (fabsf(gz - 6) < 0.2f && fmodf(gx, 6.0f) < 3.0f) return M_LANE;
            if ((gx < ROADW + 3 || gx > CELL - 3) && gz > 1.2f && gz < 10.8f && fmodf(gz, 1.6f) < 0.8f) return M_LANE;
        }
        return m;
    }
    float lx = gx - ROADW, lz = gz - ROADW;
    if (lx < 0.5f || lx > 35.5f || lz < 0.5f || lz > 35.5f) {
        float along = (lx < 0.5f || lx > 35.5f) ? lz : lx;
        return ((int)(along * 1.0f)) & 1 ? M_KERBY : M_KERBB;
    }
    int type = lot_type_at_block(bi, bj);
    if ((lx < 2.5f || lx > 33.5f || lz < 2.5f || lz > 33.5f) && type != L_PARK && type != L_GATE && type != L_LAKE && type != L_CRICKET)
        return (((x2 >> 1) + (z2 >> 1)) & 1) ? M_WALK : M_WALK2;
    return lot_material(type, lx, lz, x2, z2);
}

static void gset(float x, float z, int m)
{
    int ix = (int)((x - GMIN) * GRES_INV), iz = (int)((z - GMIN) * GRES_INV);
    if (ix >= 0 && iz >= 0 && ix < GN && iz < GN) g_gmap[iz * GN + ix] = (unsigned char)m;
}

static void road_features(void)
{
    int i, j;
    for (i = 0; i <= NB; i++)
        for (j = 0; j < NB; j++) {
            int dir;
            for (dir = 0; dir < 2; dir++) {
                /* dir 0: N-S road at x strip i, segment j; dir 1: E-W road at z strip i, segment j */
                float a0 = i * CELL, s0 = j * CELL + ROADW, s1 = (j + 1) * CELL;
                if (ri(4) == 0) {
                    float mid = (s0 + s1) * 0.5f;
                    float u, w;
                    for (u = a0 + 0.25f; u < a0 + ROADW; u += 0.5f)
                        for (w = mid - 0.75f; w < mid + 0.76f; w += 0.5f) {
                            int m = ((int)(u - a0)) & 1 ? M_BUMPY : M_BUMPB;
                            if (dir == 0) gset(u, w, m); else gset(w, u, m);
                        }
                }
                int np = ri(3), k;
                for (k = 0; k < np; k++) {
                    float pu = a0 + rr(1.5f, ROADW - 1.5f), pw = rr(s0 + 4, s1 - 4);
                    float rad = rr(0.5f, 1.0f), u, w;
                    for (u = pu - rad; u <= pu + rad; u += 0.5f)
                        for (w = pw - rad * 1.3f; w <= pw + rad * 1.3f; w += 0.5f) {
                            float du = (u - pu) / rad, dw = (w - pw) / (rad * 1.3f);
                            if (du * du + dw * dw <= 1) {
                                if (dir == 0) gset(u, w, M_POTHOLE); else gset(w, u, M_POTHOLE);
                            }
                        }
                }
            }
        }
}

static void mark_buildings(void)
{
    int s;
    for (s = 0; s < nsolids; s++) {
        Rect *r = &solids[s];
        if ((r->x1 - r->x0) < 2 || (r->z1 - r->z0) < 2) continue;
        float x, z;
        for (x = r->x0 + 0.25f; x < r->x1; x += 0.5f)
            for (z = r->z0 + 0.25f; z < r->z1; z += 0.5f) {
                int ix = (int)((x - GMIN) * GRES_INV), iz = (int)((z - GMIN) * GRES_INV);
                if (ix >= 0 && iz >= 0 && ix < GN && iz < GN) {
                    unsigned char *m = &g_gmap[iz * GN + ix];
                    if (*m != M_WATER && *m != M_WATER2) *m = M_BLD;
                }
            }
    }
}

/* ----------------------------------------------------------- names */

static const char *hood_names[3][3] = {
    { "Gandhi Nagar", "Nehru Chowk", "Lajpat Nagar" },
    { "Chandni Bazaar", "Shanti Vihar", "Sadar Bazaar" },
    { "Civil Lines", "Bandra Colony", "Juhu Galli" },
};

const char *world_place_name(int lot)
{
    if (lot < 0 || lot >= NLOTS) return "Somewhere";
    return g_lots[lot].name;
}

/* ------------------------------------------------------------- init */

void world_init(uint32_t seed)
{
    int i, j;
    wrng = seed ? seed : 1;
    nparts = nsolids = nlamps = 0;

    /* assign lot types */
    for (j = 0; j < NB; j++)
        for (i = 0; i < NB; i++) {
            Lot *L = &g_lots[j * NB + i];
            memset(L, 0, sizeof(*L));
            L->bi = i; L->bj = j;
            L->x0 = i * CELL + ROADW;
            L->z0 = j * CELL + ROADW;
            L->type = (ri(100) < 12) ? L_PARK : L_BUILD;
            L->name = hood_names[j * 3 / NB][i * 3 / NB];
        }
    struct { int i, j, t; const char *n; } fixed[] = {
        { 3, 3, L_TEMPLE, "Shiv Mandir" },
        { 9, 4, L_GATE, "Vijay Gate" },
        { 6, 8, L_STATION, "Central Station" },
        { 11, 10, L_PALACE, "Moti Mahal" },
        { 4, 10, L_MARKET, "Chor Bazaar" },
        { 8, 2, L_MARKET, "Sabzi Mandi" },
        { 2, 7, L_CRICKET, "Cricket Maidan" },
        { 10, 7, L_LAKE, "Kamal Talab" },
        { 1, 1, L_PUMP, "CNG Pump" },
        { 12, 3, L_PUMP, "CNG Pump" },
        { 6, 5, L_PUMP, "CNG Pump" },
        { 2, 12, L_PUMP, "CNG Pump" },
        { 12, 12, L_PUMP, "CNG Pump" },
        { 7, 6, L_GARAGE, "Pappu Auto Works" },
        { 0, 4, L_GARAGE, "Pappu Auto Works" },
        { 13, 8, L_GARAGE, "Pappu Auto Works" },
        { 7, 12, L_GARAGE, "Pappu Auto Works" },
    };
    for (i = 0; i < (int)(sizeof(fixed) / sizeof(fixed[0])); i++) {
        Lot *L = &g_lots[fixed[i].j * NB + fixed[i].i];
        L->type = fixed[i].t;
        L->name = fixed[i].n;
    }

    /* geometry */
    for (j = 0; j < NB; j++)
        for (i = 0; i < NB; i++) {
            Lot *L = &g_lots[j * NB + i];
            L->first_part = nparts;
            L->first_solid = nsolids;
            switch (L->type) {
            case L_BUILD: build_lot_buildings(L); break;
            case L_PARK: build_park(L, 9); break;
            case L_TEMPLE: build_temple(L); break;
            case L_GATE: build_gate(L); break;
            case L_STATION: build_station(L); break;
            case L_PALACE: build_palace(L); break;
            case L_MARKET: build_market(L); break;
            case L_PUMP: build_pump(L); break;
            case L_GARAGE: build_garage(L); break;
            case L_CRICKET: build_cricket(L); break;
            case L_LAKE: build_lake(L); break;
            }
            /* street lamps at the lot corners facing the junctions */
            if ((i + j) % 2 == 0) build_lamp(L->x0 + 0.9f, L->z0 + 0.9f, -0.7f, -0.7f);
            else build_lamp(L->x0 + 35.1f, L->z0 + 35.1f, 0.7f, 0.7f);
            L->nparts = nparts - L->first_part;
            L->nsolid = nsolids - L->first_solid;
        }
    for (j = 0; j < NB; j++) {
        Lot *L = &g_lots[NB * NB + j];
        memset(L, 0, sizeof(*L));
        L->type = L_PARK;
        L->bi = NB; L->bj = j;
        L->x0 = CITY + 2; L->z0 = j * CELL + 6;
        L->name = "Chowpatty Beach";
        L->first_part = nparts;
        L->first_solid = nsolids;
        build_promenade(L, j);
        L->nparts = nparts - L->first_part;
        L->nsolid = nsolids - L->first_solid;
    }

    /* ground map */
    for (j = 0; j < GN; j++) {
        float z = GMIN + (j + 0.5f) / GRES_INV;
        for (i = 0; i < GN; i++) {
            float x = GMIN + (i + 0.5f) / GRES_INV;
            g_gmap[j * GN + i] = (unsigned char)base_material(x, z, i, j);
        }
    }
    road_features();
    mark_buildings();
}

/* ---------------------------------------------------------- queries */

int world_lot_at(float x, float z)
{
    if (x < 0 || z < 0) return -1;
    int bi = (int)(x / CELL), bj = (int)(z / CELL);
    if (bi >= NB || bj >= NB) return -1;
    if (x - bi * CELL < ROADW || z - bj * CELL < ROADW) return -1;
    return bj * NB + bi;
}

int world_ground_mat(float x, float z)
{
    int ix = (int)((x - GMIN) * GRES_INV), iz = (int)((z - GMIN) * GRES_INV);
    if (ix < 0 || iz < 0 || ix >= GN || iz >= GN) return x > CITY ? M_WATER : M_FIELD;
    return g_gmap[iz * GN + ix];
}

int world_is_road(float x, float z)
{
    if (x < 0 || z < 0 || x > CITY || z > CITY) return 0;
    int bi = (int)(x / CELL), bj = (int)(z / CELL);
    return (x - bi * CELL < ROADW) || (z - bj * CELL < ROADW);
}

static int collide_rect(const Rect *r, float *x, float *z, float rad, float *nx, float *nz)
{
    float cx = *x < r->x0 ? r->x0 : (*x > r->x1 ? r->x1 : *x);
    float cz = *z < r->z0 ? r->z0 : (*z > r->z1 ? r->z1 : *z);
    float dx = *x - cx, dz = *z - cz;
    float d2 = dx * dx + dz * dz;
    if (d2 >= rad * rad) return 0;
    if (d2 > 1e-8f) {
        float d = sqrtf(d2);
        *nx = dx / d; *nz = dz / d;
        *x = cx + *nx * rad;
        *z = cz + *nz * rad;
    } else {
        /* center inside: push out along smallest axis */
        float l = *x - r->x0, rgt = r->x1 - *x, b = *z - r->z0, t = r->z1 - *z;
        float m = l; *nx = -1; *nz = 0;
        if (rgt < m) { m = rgt; *nx = 1; *nz = 0; }
        if (b < m) { m = b; *nx = 0; *nz = -1; }
        if (t < m) { m = t; *nx = 0; *nz = 1; }
        if (*nx < 0) *x = r->x0 - rad;
        else if (*nx > 0) *x = r->x1 + rad;
        else if (*nz < 0) *z = r->z0 - rad;
        else *z = r->z1 + rad;
    }
    return 1;
}

static int lot_index_for_block(int bi, int bj)
{
    if (bj < 0 || bj >= NB) return -1;
    if (bi >= 0 && bi < NB) return bj * NB + bi;
    if (bi == NB) return NB * NB + bj;   /* promenade strip */
    return -1;
}

int world_collide(float *x, float *z, float r, float *nx, float *nz)
{
    int hit = 0, di, dj;
    int bi = (int)floorf(*x / CELL), bj = (int)floorf(*z / CELL);
    for (dj = -1; dj <= 1; dj++)
        for (di = -1; di <= 1; di++) {
            int li = lot_index_for_block(bi + di, bj + dj);
            if (li < 0) continue;
            Lot *L = &g_lots[li];
            int s;
            for (s = 0; s < L->nsolid; s++)
                if (collide_rect(&solids[L->first_solid + s], x, z, r, nx, nz)) hit = 1;
        }
    if (*x < WMIN_X + r) { *x = WMIN_X + r; *nx = 1; *nz = 0; hit = 1; }
    if (*x > WMAX_X - r) { *x = WMAX_X - r; *nx = -1; *nz = 0; hit = 1; }
    if (*z < WMIN_Z + r) { *z = WMIN_Z + r; *nx = 0; *nz = 1; hit = 1; }
    if (*z > WMAX_Z - r) { *z = WMAX_Z - r; *nx = 0; *nz = -1; hit = 1; }
    return hit;
}

int world_solid_at(float x, float z, float r)
{
    float nx, nz;
    return world_collide(&x, &z, r, &nx, &nz);
}

int world_sidewalk_spot(uint32_t *rng, float *x, float *z, float *face_yaw)
{
    for (;;) {
        int li = (int)(rng_next(rng) % (NB * NB));
        Lot *L = &g_lots[li];
        if (L->type == L_LAKE) continue;
        int side = rng_next(rng) & 3;
        float t = 5 + rng_f(rng) * 26;
        float px, pz, yaw;
        switch (side) {
        case 0: px = L->x0 + t; pz = L->z0 + 1.2f; yaw = 3.14159f; break;
        case 1: px = L->x0 + t; pz = L->z0 + 34.8f; yaw = 0; break;
        case 2: px = L->x0 + 1.2f; pz = L->z0 + t; yaw = -1.5708f; break;
        default: px = L->x0 + 34.8f; pz = L->z0 + t; yaw = 1.5708f; break;
        }
        if (world_solid_at(px, pz, 0.6f)) continue;
        *x = px; *z = pz;
        if (face_yaw) *face_yaw = yaw;
        return li;
    }
}

int world_find_lots(int type, int *out, int max)
{
    int i, n = 0;
    for (i = 0; i < NB * NB && n < max; i++)
        if (g_lots[i].type == type) out[n++] = i;
    return n;
}

void world_lot_center(int lot, float *x, float *z)
{
    *x = g_lots[lot].x0 + 18;
    *z = g_lots[lot].z0 + 18;
}

/* ---------------------------------------------------------- drawing */

static const uint32_t gpal[M_COUNT] = {
    [M_ROAD] = 0x4a4c50, [M_ROAD2] = 0x55565a, [M_LANE] = 0xe6e6dc,
    [M_KERBY] = 0xe8c21e, [M_KERBB] = 0x26262a, [M_WALK] = 0xa49e92, [M_WALK2] = 0x968f84,
    [M_DIRT] = 0xb99c74, [M_DIRT2] = 0xb0926c, [M_GRASS] = 0x5f9a3c, [M_GRASS2] = 0x578f36,
    [M_SAND] = 0xe2cf9c, [M_SAND2] = 0xdac795, [M_WATER] = 0x2f72a2, [M_WATER2] = 0x2b6a98,
    [M_PAVE] = 0xcdbb98, [M_PAVE2] = 0xc2b08e, [M_CONC] = 0xb6b6ae, [M_OIL] = 0x6e6a64,
    [M_RED] = 0xb07454, [M_RED2] = 0xa66c4c, [M_POTHOLE] = 0x2a2a2a, [M_BUMPY] = 0xe8c21e,
    [M_BUMPB] = 0x222222, [M_PITCH] = 0xcbb27c, [M_FIELD] = 0x86a24e, [M_FIELD2] = 0x7e9a48,
    [M_MARBLE] = 0xece9e2, [M_POOL] = 0x3a90c8, [M_PROM] = 0xc4b8a8, [M_PROM2] = 0xb8ac9c,
    [M_BLD] = 0x6a6a6a,
};

uint32_t world_mat_color(int m) { return gpal[m]; }

void world_draw_ground(float px, float pz, float pyaw, int headlights)
{
    Camera *c = &g_cam;
    int x, y, m;
    uint32_t rowpal[M_COUNT];
    float light = c->ambient + c->diffuse * (c->sun.y > 0 ? c->sun.y : 0) + 0.08f;
    uint32_t litpal[M_COUNT];
    for (m = 0; m < M_COUNT; m++) litpal[m] = col_scale(gpal[m], light);
    float hfx = sinf(pyaw), hfz = cosf(pyaw);

    for (y = 0; y < SH; y++) {
        float a = (SH * 0.5f - (y + 0.5f)) / c->focal;
        float dy = c->fwd.y + c->up.y * a;
        if (dy > -1e-4f) continue;
        float t = -c->pos.y / dy;
        float *zp = g_zbuf + y * SW;
        uint32_t *fp = g_fb + y * SW;
        float fogf = (t - c->fog_near) / (c->fog_far - c->fog_near);
        if (fogf >= 1.0f) {
            for (x = 0; x < SW; x++) fp[x] = c->fog;
            continue;
        }
        if (fogf < 0) fogf = 0;
        for (m = 0; m < M_COUNT; m++) rowpal[m] = col_lerp(litpal[m], c->fog, fogf);
        float b0 = (0.5f - SW * 0.5f) / c->focal;
        float dx0 = c->fwd.x + c->up.x * a + c->right.x * b0;
        float dz0 = c->fwd.z + c->up.z * a + c->right.z * b0;
        float hx = c->pos.x + t * dx0, hz = c->pos.z + t * dz0;
        float sx = t * c->right.x / c->focal, sz = t * c->right.z / c->focal;
        float iz = 1.0f / t;
        int fx = (int)((hx - GMIN) * GRES_INV * 65536.0f);
        int fz = (int)((hz - GMIN) * GRES_INV * 65536.0f);
        int fsx = (int)(sx * GRES_INV * 65536.0f);
        int fsz = (int)(sz * GRES_INV * 65536.0f);
        int lit = headlights && t < 40;
        for (x = 0; x < SW; x++) {
            int ix = fx >> 16, jz = fz >> 16;
            if ((unsigned)ix < GN && (unsigned)jz < GN) m = g_gmap[jz * GN + ix];
            else m = (ix >= GN) ? M_WATER : M_FIELD;
            uint32_t col = rowpal[m];
            if (lit) {
                float rx = hx - px, rz = hz - pz;
                float f = rx * hfx + rz * hfz;
                if (f > 0.5f && f < 30) {
                    float l = rx * hfz - rz * hfx;
                    float w = 1.0f + f * 0.4f;
                    if (l > -w && l < w) {
                        float k = (1.0f - f / 30.0f) * (1.0f - (l * l) / (w * w));
                        col = col_lerp(col, col_scale(gpal[m], 1.0f), k * 0.85f);
                    }
                }
                hx += sx; hz += sz;
            }
            fp[x] = col;
            zp[x] = iz;
            fx += fsx; fz += fsz;
        }
    }
}

static int lot_visible(const Lot *L, float *dist)
{
    float cx = L->x0 + 18, cz = L->z0 + 18;
    if (L->bi == NB) { cx = CITY + 16; cz = L->z0 + 18; }
    V3 d = v3sub(v3(cx, 8, cz), g_cam.pos);
    float z = v3dot(d, g_cam.fwd);
    float x = v3dot(d, g_cam.right);
    float R = (L->bi == NB) ? 45.0f : 34.0f;
    float hd = sqrtf(d.x * d.x + d.z * d.z);
    *dist = hd;
    if (hd > g_cam.fog_far + R) return 0;
    if (z < -R) return 0;
    float k = (SW * 0.5f) / g_cam.focal;
    if (fabsf(x) > z * k + R * 1.6f) return 0;
    return 1;
}

void world_draw_lots(void)
{
    int li, p;
    for (li = 0; li < NLOTS; li++) {
        Lot *L = &g_lots[li];
        float dist;
        if (!lot_visible(L, &dist)) continue;
        int skip_detail = dist > 100;
        for (p = 0; p < L->nparts; p++) {
            Part *P = &parts[L->first_part + p];
            if (P->detail && skip_detail) continue;
            g_pat_seed = P->seed;
            g_pat_alt = P->alt;
            gfx_hex(P->c, P->cs, P->ct, P->pat);
        }
    }
}

void world_draw_lamps(void)
{
    if (g_cam.night < 0.3f) return;
    int i;
    float k = (g_cam.night - 0.3f) * 1.4f;
    if (k > 1) k = 1;
    for (i = 0; i < nlamps; i++) {
        V3 p = lamps[i];
        float d = gfx_depth(p);
        if (d < 0.5f || d > 160) continue;
        float s = 0.9f;
        V3 r = v3scale(g_cam.right, s), u = v3scale(g_cam.up, s);
        uint32_t c = col_scale(lampcol[i], k);
        gfx_quad(v3sub(v3sub(p, r), u), v3sub(v3add(p, r), u), v3add(v3add(p, r), u), v3add(v3sub(p, r), u),
                 v3scale(g_cam.fwd, -1), c, PAT_GLOW, 0, 0, 0);
        r = v3scale(r, 0.45f); u = v3scale(u, 0.45f);
        gfx_quad(v3sub(v3sub(p, r), u), v3sub(v3add(p, r), u), v3add(v3add(p, r), u), v3add(v3sub(p, r), u),
                 v3scale(g_cam.fwd, -1), c, PAT_GLOW, 0, 0, 0);
    }
}
