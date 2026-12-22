#ifndef WORLD_H
#define WORLD_H

#include "gfx.h"

#define CELL   48.0f
#define ROADW  12.0f
#define NB     14
#define CITY   (NB * CELL + ROADW)     /* 684 m */
#define GRES_INV 2                     /* ground map: 0.5 m cells */
#define GMIN   (-48.0f)
#define GN     1680                    /* covers GMIN .. GMIN+840 */

#define BEACH_X  (CITY + 16.0f)        /* promenade ends, sand starts */
#define SEA_X    (CITY + 44.0f)        /* water starts */

/* world limits for the player */
#define WMIN_X (-30.0f)
#define WMAX_X (SEA_X + 4.0f)
#define WMIN_Z (-30.0f)
#define WMAX_Z (CITY + 30.0f)

enum {
    M_ROAD, M_ROAD2, M_LANE, M_KERBY, M_KERBB, M_WALK, M_WALK2,
    M_DIRT, M_DIRT2, M_GRASS, M_GRASS2, M_SAND, M_SAND2, M_WATER, M_WATER2,
    M_PAVE, M_PAVE2, M_CONC, M_OIL, M_RED, M_RED2, M_POTHOLE, M_BUMPY, M_BUMPB,
    M_PITCH, M_FIELD, M_FIELD2, M_MARBLE, M_POOL, M_PROM, M_PROM2, M_BLD,
    M_COUNT
};

enum {
    L_BUILD, L_PARK, L_TEMPLE, L_GATE, L_STATION, L_PALACE, L_MARKET,
    L_PUMP, L_GARAGE, L_CRICKET, L_LAKE,
};

typedef struct { float x0, z0, x1, z1; } Rect;

typedef struct {
    int type;
    int bi, bj;            /* block index */
    float x0, z0;          /* interior origin (36 x 36) */
    int first_part, nparts;
    int first_solid, nsolid;
    const char *name;      /* landmark name or neighbourhood */
} Lot;

#define NLOTS (NB * NB + NB)   /* city lots + promenade strips */
extern Lot g_lots[NLOTS];
extern unsigned char g_gmap[GN * GN];

void world_init(uint32_t seed);
void world_draw_ground(float px, float pz, float pyaw, int headlights);
void world_draw_lots(void);
void world_draw_lamps(void);   /* night glow sprites */

int  world_lot_at(float x, float z);          /* -1 on road / outside */
int  world_ground_mat(float x, float z);
int  world_is_road(float x, float z);
/* circle vs static world; pushes position out; returns 1 on hit and sets normal */
int  world_collide(float *x, float *z, float r, float *nx, float *nz);
/* point inside a solid? */
int  world_solid_at(float x, float z, float r);

/* random sidewalk position next to a road, returns lot index */
int  world_sidewalk_spot(uint32_t *rng, float *x, float *z, float *face_yaw);
const char *world_place_name(int lot);

/* special zones */
int  world_find_lots(int type, int *out, int max);
void world_lot_center(int lot, float *x, float *z);

/* minimap image: 128x128 colors of the city */
extern uint32_t g_minimap[128 * 128];
uint32_t world_mat_color(int m);

uint32_t rng_next(uint32_t *s);
float rng_f(uint32_t *s);   /* 0..1 */

#endif
