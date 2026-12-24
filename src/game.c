/* AUTO RICKSHAW RAJA - gameplay */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "gfx.h"
#include "world.h"
#include "audio.h"

#define PI 3.14159265f
#define DAY_START 7.0f
#define DAY_END 22.0f
#define SEC_PER_HOUR 40.0f

static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float wrap_pi(float a)
{
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}

static uint32_t grng = 1;
static float frand(void) { return rng_f(&grng); }
static int irand(int n) { return (int)(rng_next(&grng) % (uint32_t)n); }

/* ============================================================ state */

enum { ST_TITLE, ST_HELP, ST_PLAY, ST_PAUSE, ST_SHOP, ST_DAYEND, ST_GAMEOVER };
static int state = ST_TITLE;
static int menu_sel;
static Input prev, cur;
#define PRESSED(f) (cur.f && !prev.f)

static float tsec;          /* global clock */
static float tod = DAY_START;
static int day = 1;
static int strikes;
static int money, money_day_start, rides_today, best_fare_today, cows_today;
static int total_earned, total_rides, total_cows;
static int rank;
static int show_map;
static int cam_mode;
static float shake;
static float rain, rain_target, rain_timer;
static int radio = 1;
float g_rumble;
int g_kbd_prompts;
#define KP(kbd, pad) (g_kbd_prompts ? (kbd) : (pad))

/* upgrades */
static int up_engine, up_handling, up_horn, up_tank, up_shocks, paint;
static int paints_owned = 1;   /* bitmask */

/* ============================================================ player */

typedef struct {
    float x, z, yaw;
    float vx, vz;
    float steer;
    float lean, leanv;
    float bounce, bouncev;
    float fuel;
    int tipped;
    float tip_t, two_t, drift_t;
    float bump_cd;
    float yawrate, fwd;
    float horn_t;
} Auto;
static Auto P;

/* ============================================================ passengers */

enum { PT_COMMUTER, PT_OFFICE, PT_AUNTY, PT_COLLEGE, PT_TOURIST, PT_STAR, PT_COUNT };

typedef struct {
    const char *name;
    uint32_t cloth, marker;
    float pay, time, bump, thrill;
    const char *hail[2];
    const char *crash[2];
    const char *stunt[2];
    const char *hurry[2];
    const char *happy[2];
} PType;

static const PType ptypes[PT_COUNT] = {
    { "Commuter", 0x4a7ac8, 0x30e060, 1.0f, 1.0f, 1.0f, 0.0f,
      { "Bhaiya, %s chaloge?", "%s jaana hai. Meter se!" },
      { "Arre! Dekh ke chalao!", "Kya kar rahe ho bhai?" },
      { "Arre waah, bhaiya!", "Theek hai, theek hai..." },
      { "Thoda jaldi, bhaiya.", "Kitna time lagega?" },
      { "Badhiya chalate ho!", "Shukriya bhaiya!" } },
    { "Office Babu", 0xe8e8f0, 0x40c0ff, 1.25f, 0.75f, 1.0f, 0.4f,
      { "Late for office! %s, JALDI!", "Boss will kill me! %s!" },
      { "My laptop!! Careful!", "Insurance nahi hai mera!" },
      { "Yes! Faster!", "Shortcut! Good!" },
      { "FASTER! Meeting at 10!", "Signal toh tod do yaar!" },
      { "Made it! Keep the change!", "Promotion pakka! Thanks!" } },
    { "Aunty-ji", 0xe0287a, 0xff70c0, 1.1f, 1.45f, 2.0f, -1.0f,
      { "Beta, %s. Aaram se, haan?", "Eggs hain bag mein. %s." },
      { "Hai Ram! Mere eggs!", "Beta, DHIRE! Dhire chalao!" },
      { "Bhagwan bachaaye!", "Tumhari mummy ko bataungi!" },
      { "Koi jaldi nahi, beta.", "Aaram se, haan." },
      { "Jeete raho beta! Ladoo lo.", "Kitne sanskaari driver ho!" } },
    { "College Bro", 0xf0a020, 0xffd020, 0.9f, 1.0f, 0.6f, 1.0f,
      { "Bro! %s! Full speed!", "Bhai stunt dikha! %s!" },
      { "Ouch! Bhai OP crash!", "Haha bach gaye!" },
      { "WOOO! Bhai OP!", "Insta pe daalunga!" },
      { "Bhai bullock cart hai kya?", "Thoda tez, bro!" },
      { "Legend driver! 5 stars!", "Bhai tu toh hero hai!" } },
    { "Tourist", 0xf06040, 0xa070ff, 1.8f, 1.2f, 1.2f, 0.3f,
      { "Namaste! %s, please?", "Is this way to %s?" },
      { "Oh my god!", "Is this normal here?!" },
      { "Wow! Like a movie!", "Incredible!!" },
      { "Are we lost?", "How much longer?" },
      { "Incredible India! Big tip!", "Best tuk-tuk ever!" } },
    { "Film Star", 0x101010, 0xffe060, 3.5f, 0.9f, 1.5f, 0.6f,
      { "Shh, it's me! %s, quick!", "Paparazzi! Drive to %s!" },
      { "My face is my fortune!", "Darling, NO!" },
      { "Just like my action film!", "Bilkul hero style!" },
      { "My shoot starts soon!", "Darling, chop chop!" },
      { "You're a STAR, darling!", "Autograph for you!" } },
};

#define NWAIT 8
typedef struct { int active; float x, z, yaw; int type; int lot; } Waiter;
static Waiter waiters[NWAIT];

static struct {
    int active, type, lot;
    float dx, dz;
    float t_left, t_total;
    float fare, mood, tipjar;
    float dist;
    float nag_t;
} ride;

static int ride_offer = -1;   /* index of nearby waiter */

/* ============================================================ traffic */

enum { CAR_TAXI, CAR_SEDAN, CAR_BUS, CAR_TRUCK, CAR_AUTO, CAR_SCOOTER };

typedef struct {
    int type;
    int ni, nj, dir;
    float s, speed, maxspd;
    float x, z, yaw;
    float half, rad;
    uint32_t col, col2;
    float stuck, ghost, honk_cd, nm_cd, hit_cd;
} Car;
#define NCARS 46
static Car cars[NCARS];

static const int DX[4] = { 1, 0, -1, 0 }, DZ[4] = { 0, 1, 0, -1 };

typedef struct {
    float x, z, yaw, tx, tz, timer, flee, walk;
    int sitting;
    float dodge_cd, hit_cd;
} Cow;
#define NCOWS 30
static Cow cows[NCOWS];

#define NGARL 40
static struct { float x, z; int got; } garl[NGARL];
static int garl_got;

/* ============================================================ popups */

typedef struct { char txt[48]; uint32_t col; float t; int big; } Popup;
#define NPOP 5
static Popup pops[NPOP];
static char speech[64];
static float speech_t;
static uint32_t speech_col;
static char banner[48];
static float banner_t;

static int tut_step;
static float tut_t;
static int combo_n;
static float combo_t;

static void popup(const char *s, uint32_t col, int big)
{
    int i, best = 0;
    for (i = 0; i < NPOP; i++) if (pops[i].t < pops[best].t) best = i;
    snprintf(pops[best].txt, sizeof(pops[best].txt), "%s", s);
    pops[best].col = col;
    pops[best].t = big ? 2.2f : 1.8f;
    pops[best].big = big;
}

static void say(const char *s, uint32_t col)
{
    snprintf(speech, sizeof(speech), "%s", s);
    speech_t = 3.5f;
    speech_col = col;
}

static void say_fmt(const char *f, const char *arg, uint32_t col)
{
    char b[96];
    snprintf(b, sizeof(b), f, arg);
    say(b, col);
}

static void show_banner(const char *s)
{
    snprintf(banner, sizeof(banner), "%s", s);
    banner_t = 3.0f;
}

static void money_str(char *out, int v)
{
    char tmp[24];
    int neg = v < 0;
    if (neg) v = -v;
    int n = snprintf(tmp, sizeof(tmp), "%d", v);
    /* Indian grouping: 12,34,567 */
    char res[32];
    int ri2 = 0, i, len = n;
    for (i = 0; i < len; i++) {
        res[ri2++] = tmp[i];
        int left = len - i - 1;
        if (left > 0 && (left == 3 || (left > 3 && (left - 3) % 2 == 0))) res[ri2++] = ',';
    }
    res[ri2] = 0;
    sprintf(out, "%sRs %s", neg ? "-" : "", res);
}

static const char *rank_names[] = { "Naya Driver", "Gully Driver", "Chowk Champion", "Road Raja", "Auto Samrat", "AUTO RAJA" };
static const int rank_req[] = { 0, 1500, 4000, 8000, 15000, 30000 };

static void earn(int v)
{
    money += v;
    if (v > 0) total_earned += v;
    while (rank < 5 && total_earned >= rank_req[rank + 1]) {
        rank++;
        char b[48];
        snprintf(b, sizeof(b), "PROMOTED: %s!", rank_names[rank]);
        show_banner(b);
        audio_sfx(SFX_FANFARE, 0.8f);
    }
}

/* ============================================================ setup */

static float node_pos(int n) { return n * CELL + ROADW * 0.5f; }

static void car_place(Car *c)
{
    for (;;) {
        int pi = (int)(P.x / CELL), pj = (int)(P.z / CELL);
        c->ni = pi + irand(9) - 4;
        c->nj = pj + irand(9) - 4;
        if (c->ni < 0 || c->nj < 0 || c->ni > NB || c->nj > NB) continue;
        c->dir = irand(4);
        int ti = c->ni + DX[c->dir], tj = c->nj + DZ[c->dir];
        if (ti < 0 || tj < 0 || ti > NB || tj > NB) continue;
        c->s = frand() * CELL;
        float lx = -DZ[c->dir] * 3.0f, lz = DX[c->dir] * 3.0f;
        c->x = node_pos(c->ni) + DX[c->dir] * c->s + lx;
        c->z = node_pos(c->nj) + DZ[c->dir] * c->s + lz;
        float dx = c->x - P.x, dz = c->z - P.z;
        if (dx * dx + dz * dz < 30 * 30) continue;
        c->yaw = atan2f((float)DX[c->dir], (float)DZ[c->dir]);
        return;
    }
}

static void init_cars(void)
{
    int i;
    for (i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        memset(c, 0, sizeof(*c));
        int r = irand(100);
        c->type = r < 22 ? CAR_TAXI : r < 45 ? CAR_SEDAN : r < 55 ? CAR_BUS : r < 65 ? CAR_TRUCK : r < 85 ? CAR_AUTO : CAR_SCOOTER;
        static const uint32_t sedan_cols[] = { 0xf0f0f0, 0xc03030, 0x3050a0, 0x909898, 0x202020, 0xd0c090 };
        switch (c->type) {
        case CAR_TAXI: c->half = 2.1f; c->rad = 0.9f; c->col = 0x141414; c->col2 = 0xf2c81e; c->maxspd = 11; break;
        case CAR_SEDAN: c->half = 2.1f; c->rad = 0.9f; c->col = sedan_cols[irand(6)]; c->col2 = c->col; c->maxspd = 12; break;
        case CAR_BUS: c->half = 4.8f; c->rad = 1.3f; c->col = 0xc8242a; c->col2 = 0xe8e0d0; c->maxspd = 8; break;
        case CAR_TRUCK: c->half = 3.6f; c->rad = 1.25f; c->col = 0xf07a18; c->col2 = (irand(2) ? 0x2f9a4a : 0xd02a6a); c->maxspd = 8; break;
        case CAR_AUTO: c->half = 1.3f; c->rad = 0.75f; c->col = irand(2) ? 0x2e9a3c : 0xf2c81e; c->col2 = irand(2) ? 0xf2c81e : 0x1a1a1a; c->maxspd = 10; break;
        default: c->half = 0.9f; c->rad = 0.45f; c->col = sedan_cols[irand(6)]; c->col2 = 0x3a3a3a; c->maxspd = 12; break;
        }
        c->maxspd *= 0.85f + frand() * 0.3f;
        c->speed = c->maxspd;
        car_place(c);
    }
}

static void cow_new_target(Cow *w)
{
    int k;
    for (k = 0; k < 8; k++) {
        float tx = w->x + (frand() - 0.5f) * 24, tz = w->z + (frand() - 0.5f) * 24;
        if (world_is_road(tx, tz) && !world_solid_at(tx, tz, 1.0f)) { w->tx = tx; w->tz = tz; return; }
    }
    w->tx = w->x; w->tz = w->z;
}

static void init_cows(void)
{
    int i;
    for (i = 0; i < NCOWS; i++) {
        Cow *w = &cows[i];
        memset(w, 0, sizeof(*w));
        for (;;) {
            int ni = (int)(P.x / CELL) + irand(9) - 4, nj = (int)(P.z / CELL) + irand(9) - 4;
            if (ni < 0 || nj < 0 || ni > NB || nj >= NB) continue;
            float x = node_pos(ni) + (frand() - 0.5f) * 8, z = nj * CELL + ROADW + frand() * (CELL - ROADW);
            if (irand(2)) { float t = x; x = z; z = t; }
            float dx = x - P.x, dz = z - P.z;
            if (dx * dx + dz * dz < 40 * 40) continue;
            w->x = x; w->z = z;
            break;
        }
        w->yaw = frand() * 2 * PI;
        w->sitting = irand(100) < 30;
        w->timer = frand() * 5;
        cow_new_target(w);
    }
}

static void spawn_waiter(int i)
{
    Waiter *w = &waiters[i];
    int tries;
    for (tries = 0; tries < 400; tries++) {
        w->lot = world_sidewalk_spot(&grng, &w->x, &w->z, &w->yaw);
        float dx = w->x - P.x, dz = w->z - P.z;
        float d2 = dx * dx + dz * dz;
        if (d2 > 50 * 50 && d2 < 240 * 240) break;
    }
    int r = irand(100);
    int star_ok = rank >= 2;
    w->type = r < 36 ? PT_COMMUTER : r < 56 ? PT_OFFICE : r < 72 ? PT_AUNTY : r < 87 ? PT_COLLEGE : r < 97 || !star_ok ? PT_TOURIST : PT_STAR;
    w->active = 1;
}

static void init_garlands(void)
{
    int i;
    int parks[64];
    int np = world_find_lots(L_PARK, parks, 64);
    for (i = 0; i < NGARL; i++) {
        garl[i].got = 0;
        if (i < 6) {          /* on the beach */
            garl[i].x = BEACH_X + 6 + frand() * 18;
            garl[i].z = 30 + i * 110 + frand() * 40;
        } else if (i < 6 + np && i < 20) {
            float cx, cz;
            world_lot_center(parks[i - 6], &cx, &cz);
            garl[i].x = cx; garl[i].z = cz;
        } else {
            float yaw;
            world_sidewalk_spot(&grng, &garl[i].x, &garl[i].z, &yaw);
        }
    }
    garl_got = 0;
}

static void reset_player(void)
{
    memset(&P, 0, sizeof(P));
    P.x = 7 * CELL + 6.0f - 3.0f;
    P.z = 6 * CELL + 30.0f;
    P.yaw = 0;
    P.fuel = 100;
}

static void new_game(void)
{
    grng = 0xA070 + (uint32_t)(tsec * 1000);
    money = 200;
    day = 1;
    strikes = 0;
    tod = DAY_START;
    up_engine = up_handling = up_horn = up_tank = up_shocks = 0;
    paint = 0;
    paints_owned = 1;
    total_earned = total_rides = total_cows = 0;
    rank = 0;
    rides_today = best_fare_today = cows_today = 0;
    money_day_start = money;
    reset_player();
    memset(&ride, 0, sizeof(ride));
    init_cars();
    init_cows();
    init_garlands();
    int i;
    for (i = 0; i < NWAIT; i++) spawn_waiter(i);
    /* first fare close by so the player learns quickly */
    waiters[0].x = P.x - 4.2f;
    waiters[0].z = P.z + 22;
    waiters[0].yaw = -PI / 2;
    waiters[0].type = PT_COMMUTER;
    waiters[0].lot = world_lot_at(P.x - 7, P.z + 22);
    rain = rain_target = 0;
    rain_timer = 120 + frand() * 200;
    show_banner("DAY 1: Earn the rent!");
    tut_step = 0;
    tut_t = 0;
    state = ST_PLAY;
}

void game_init(uint32_t seed)
{
    world_init(seed ? seed : 0xB0B0);
    grng = seed ^ 0x5eed;
    reset_player();
    init_cars();
    init_cows();
    state = ST_TITLE;
    audio_music(radio);
}

/* ============================================================ environment */

static void setup_environment(void)
{
    Camera *c = &g_cam;
    float h = tod;
    float ang = (h - 6.0f) / 12.0f * PI;    /* 6:00 sunrise .. 18:00 sunset */
    V3 sun = v3(cosf(ang) * 0.8f, sinf(ang), 0.45f);
    float l = sqrtf(v3dot(sun, sun));
    c->sun = v3scale(sun, 1.0f / l);

    float night = clampf((h - 18.6f) / 1.4f, 0, 1);
    float dusk = clampf(1.0f - fabsf(h - 18.4f) / 1.2f, 0, 1);
    c->night = night;

    uint32_t top = 0x3f82d6, hor = 0xb4d0ea, fog = 0xc9cfcf;
    top = col_lerp(top, 0x4a4e94, dusk);
    hor = col_lerp(hor, 0xf09a5a, dusk);
    fog = col_lerp(fog, 0xc89a80, dusk);
    top = col_lerp(top, 0x070b22, night);
    hor = col_lerp(hor, 0x1c2a4a, night);
    fog = col_lerp(fog, 0x161c2c, night);
    if (rain > 0.01f) {
        top = col_lerp(top, 0x5a6068, rain * 0.8f);
        hor = col_lerp(hor, 0x808890, rain * 0.8f);
        fog = col_lerp(fog, col_scale(0x8a9098, 1.0f - night * 0.7f), rain * 0.8f);
    }
    c->sky_top = top;
    c->sky_hor = hor;
    c->fog = fog;
    c->fog_near = 45 - rain * 25;
    c->fog_far = 210 - rain * 80;
    c->ambient = lerpf(0.55f, 0.32f, night) - rain * 0.1f;
    c->diffuse = lerpf(0.55f, 0.0f, night) * (1.0f - rain * 0.7f) * (c->sun.y > 0 ? 1.0f : 0.0f);
    c->time_s = tsec;
}

/* ============================================================ models */

typedef struct { float x, y, z, cy, sy, cr, sr; } Xf;

static Xf make_xf(float x, float y, float z, float yaw, float roll)
{
    Xf t = { x, y, z, cosf(yaw), sinf(yaw), cosf(roll), sinf(roll) };
    return t;
}

static V3 xf(const Xf *t, float lx, float ly, float lz)
{
    float rx = lx * t->cr - ly * t->sr;
    float ry = lx * t->sr + ly * t->cr;
    return v3(t->x + rx * t->cy + lz * t->sy, t->y + ry, t->z - rx * t->sy + lz * t->cy);
}

static void mbox(const Xf *t, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t cs, uint32_t ct)
{
    V3 c[8] = {
        xf(t, x0, y0, z0), xf(t, x1, y0, z0), xf(t, x1, y0, z1), xf(t, x0, y0, z1),
        xf(t, x0, y1, z0), xf(t, x1, y1, z0), xf(t, x1, y1, z1), xf(t, x0, y1, z1),
    };
    gfx_hex(c, cs, ct, PAT_FLAT);
}

static void mbox_pat(const Xf *t, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t cs, uint32_t ct, int pat, uint32_t alt)
{
    V3 c[8] = {
        xf(t, x0, y0, z0), xf(t, x1, y0, z0), xf(t, x1, y0, z1), xf(t, x0, y0, z1),
        xf(t, x0, y1, z0), xf(t, x1, y1, z0), xf(t, x1, y1, z1), xf(t, x0, y1, z1),
    };
    g_pat_alt = alt;
    gfx_hex(c, cs, ct, pat);
}

/* box whose top is inset (front/back) */
static void mcabin(const Xf *t, float x0, float y0, float z0, float x1, float y1, float z1, float inx, float inz0, float inz1, uint32_t cs, uint32_t ct)
{
    V3 c[8] = {
        xf(t, x0, y0, z0), xf(t, x1, y0, z0), xf(t, x1, y0, z1), xf(t, x0, y0, z1),
        xf(t, x0 + inx, y1, z0 + inz0), xf(t, x1 - inx, y1, z0 + inz0),
        xf(t, x1 - inx, y1, z1 - inz1), xf(t, x0 + inx, y1, z1 - inz1),
    };
    gfx_hex(c, cs, ct, PAT_FLAT);
}

static void shadow(float x, float z, float yaw, float hw, float hl)
{
    Xf t = make_xf(x, 0.04f, z, yaw, 0);
    V3 a = xf(&t, -hw, 0, -hl), b = xf(&t, hw, 0, -hl), c = xf(&t, hw, 0, hl), d = xf(&t, -hw, 0, hl);
    gfx_quad(a, b, c, d, v3(0, 1, 0), 0, PAT_SHADOW, 0, 0, 0);
}

static void glow(V3 p, float s, uint32_t col)
{
    V3 r = v3scale(g_cam.right, s), u = v3scale(g_cam.up, s);
    gfx_quad(v3sub(v3sub(p, r), u), v3sub(v3add(p, r), u), v3add(v3add(p, r), u), v3add(v3sub(p, r), u),
             v3scale(g_cam.fwd, -1), col, PAT_GLOW, 0, 0, 0);
}

static int visible(float x, float z, float r)
{
    V3 d = v3sub(v3(x, 1, z), g_cam.pos);
    float dz = v3dot(d, g_cam.fwd);
    if (dz < -r) return 0;
    if (d.x * d.x + d.z * d.z > (g_cam.fog_far + r) * (g_cam.fog_far + r)) return 0;
    float dx = v3dot(d, g_cam.right);
    if (fabsf(dx) > dz * (SW * 0.5f / g_cam.focal) + r * 1.5f) return 0;
    return 1;
}

typedef struct { uint32_t body, canopy, trim; const char *name; int cost; } Paint;
static const Paint paints[] = {
    { 0x2e9a3c, 0xf2c81e, 0x1a1a1a, "Dilli Green", 0 },
    { 0xf2c81e, 0x1c1c1c, 0x1a1a1a, "Mumbai Kaali-Peeli", 250 },
    { 0xf0d020, 0xf0d020, 0x202020, "Chennai Yellow", 250 },
    { 0xf06aa8, 0xf4f0f0, 0x8a2050, "Gulabi Pink", 400 },
    { 0xff8a1e, 0x2a9a3a, 0x1a2a8a, "Tiranga", 800 },
    { 0, 0, 0, "DISCO AUTO", 1500 },
};
#define NPAINTS 6

static void draw_auto(float x, float z, float yaw, float roll, float lift, uint32_t body, uint32_t canopy,
                      uint32_t trim, int driver, int passenger_type, int lights)
{
    Xf T = make_xf(x, lift, z, yaw, roll);
    Xf *t = &T;
    /* wheels */
    mbox(t, -0.07f, 0.0f, 0.95f, 0.07f, 0.48f, 1.4f, 0x141414, 0x141414);
    mbox(t, -0.74f, 0.0f, -1.12f, -0.58f, 0.48f, -0.62f, 0x141414, 0x141414);
    mbox(t, 0.58f, 0.0f, -1.12f, 0.74f, 0.48f, -0.62f, 0x141414, 0x141414);
    /* lower body */
    mbox(t, -0.66f, 0.3f, -1.3f, 0.66f, 0.8f, 0.18f, body, body);
    /* front cowl, tapering towards the nose */
    {
        V3 c[8] = {
            xf(t, -0.5f, 0.3f, 0.18f), xf(t, 0.5f, 0.3f, 0.18f), xf(t, 0.24f, 0.45f, 1.15f), xf(t, -0.24f, 0.45f, 1.15f),
            xf(t, -0.5f, 1.15f, 0.18f), xf(t, 0.5f, 1.15f, 0.18f), xf(t, 0.2f, 1.08f, 0.95f), xf(t, -0.2f, 1.08f, 0.95f),
        };
        gfx_hex(c, body, body, PAT_FLAT);
    }
    /* mudguard + headlight */
    mbox(t, -0.14f, 0.42f, 0.95f, 0.14f, 0.55f, 1.45f, trim, trim);
    mbox(t, -0.1f, 0.92f, 1.0f, 0.1f, 1.08f, 1.12f, 0xfff4c8, 0xfff4c8);
    /* windshield frame + glass (tilted) */
    {
        V3 c[8] = {
            xf(t, -0.5f, 1.13f, 0.6f), xf(t, 0.5f, 1.13f, 0.6f), xf(t, 0.5f, 1.13f, 0.64f), xf(t, -0.5f, 1.13f, 0.64f),
            xf(t, -0.55f, 1.62f, 0.86f), xf(t, 0.55f, 1.62f, 0.86f), xf(t, 0.55f, 1.62f, 0.9f), xf(t, -0.55f, 1.62f, 0.9f),
        };
        gfx_hex(c, 0x8fb4c8, 0x8fb4c8, PAT_FLAT);
    }
    /* canopy */
    mbox(t, -0.72f, 1.62f, -1.4f, 0.72f, 1.8f, 0.92f, canopy, canopy);
    mbox(t, -0.73f, 0.8f, -1.4f, -0.66f, 1.62f, -0.45f, canopy, canopy);
    mbox(t, 0.66f, 0.8f, -1.4f, 0.73f, 1.62f, -0.45f, canopy, canopy);
    mbox(t, -0.72f, 0.8f, -1.42f, 0.72f, 1.62f, -1.33f, canopy, canopy);
    /* front pillars */
    mbox(t, -0.62f, 0.8f, 0.55f, -0.56f, 1.62f, 0.61f, trim, trim);
    mbox(t, 0.56f, 0.8f, 0.55f, 0.62f, 1.62f, 0.61f, trim, trim);
    /* tail lights */
    mbox(t, -0.6f, 0.55f, -1.32f, -0.42f, 0.68f, -1.31f, 0xe02020, 0xe02020);
    mbox(t, 0.42f, 0.55f, -1.32f, 0.6f, 0.68f, -1.31f, 0xe02020, 0xe02020);
    /* seat */
    mbox(t, -0.6f, 0.8f, -1.25f, 0.6f, 1.25f, -1.05f, 0x5a2e1e, 0x5a2e1e);
    if (driver) {
        mbox(t, -0.2f, 0.82f, 0.1f, 0.2f, 1.35f, 0.42f, 0xb8a070, 0xb8a070);   /* khaki uniform */
        mbox(t, -0.12f, 1.35f, 0.16f, 0.12f, 1.58f, 0.4f, 0x8a5a3a, 0x1a1a1a);
        mbox(t, -0.38f, 1.05f, 0.55f, 0.38f, 1.1f, 0.62f, 0x202020, 0x202020);  /* handlebar */
    }
    if (passenger_type >= 0) {
        uint32_t cl = ptypes[passenger_type].cloth;
        mbox(t, -0.45f, 0.82f, -1.0f, -0.08f, 1.38f, -0.65f, cl, cl);
        mbox(t, -0.38f, 1.38f, -0.95f, -0.15f, 1.6f, -0.72f, 0x9a6a48, passenger_type == PT_TOURIST ? 0xd8b060 : 0x1a1a1a);
    }
    /* nimbu-mirchi charm */
    mbox(t, -0.04f, 0.3f, 1.12f, 0.04f, 0.38f, 1.2f, 0xe8e030, 0xe8e030);
    mbox(t, -0.02f, 0.18f, 1.13f, 0.02f, 0.3f, 1.17f, 0x30a030, 0x30a030);
    if (lights) {
        glow(xf(t, 0, 1.0f, 1.2f), 0.5f, 0x807050);
        glow(xf(t, -0.5f, 0.62f, -1.36f), 0.18f, 0x601010);
        glow(xf(t, 0.5f, 0.62f, -1.36f), 0.18f, 0x601010);
    }
}

static void draw_car(Car *c, int lights)
{
    Xf T = make_xf(c->x, 0, c->z, c->yaw, 0);
    Xf *t = &T;
    switch (c->type) {
    case CAR_TAXI: case CAR_SEDAN: {
        float L = 2.1f;
        mbox(t, -0.85f, 0.32f, -L, 0.85f, 0.95f, L, c->col, c->col);
        mbox(t, -0.9f, 0.3f, L - 0.05f, 0.9f, 0.5f, L + 0.08f, 0xc0c0c0, 0xc0c0c0);
        mbox(t, -0.9f, 0.3f, -L - 0.08f, 0.9f, 0.5f, -L + 0.05f, 0xc0c0c0, 0xc0c0c0);
        mcabin(t, -0.8f, 0.95f, -1.2f, 0.8f, 1.6f, 0.7f, 0.08f, 0.35f, 0.4f, 0x2a3440, c->col2);
        mbox(t, -0.9f, 0, 1.0f, -0.75f, 0.6f, 1.6f, 0x141414, 0x141414);
        mbox(t, 0.75f, 0, 1.0f, 0.9f, 0.6f, 1.6f, 0x141414, 0x141414);
        mbox(t, -0.9f, 0, -1.6f, -0.75f, 0.6f, -1.0f, 0x141414, 0x141414);
        mbox(t, 0.75f, 0, -1.6f, 0.9f, 0.6f, -1.0f, 0x141414, 0x141414);
        if (c->type == CAR_TAXI) mbox(t, -0.25f, 1.6f, -0.3f, 0.25f, 1.75f, 0.0f, 0xf2c81e, 0xf2c81e);
        if (lights) {
            glow(xf(t, -0.6f, 0.75f, L + 0.15f), 0.35f, 0x706040);
            glow(xf(t, 0.6f, 0.75f, L + 0.15f), 0.35f, 0x706040);
            glow(xf(t, -0.6f, 0.75f, -L - 0.15f), 0.2f, 0x601010);
            glow(xf(t, 0.6f, 0.75f, -L - 0.15f), 0.2f, 0x601010);
        }
        break;
    }
    case CAR_BUS:
        mbox_pat(t, -1.25f, 0.45f, -4.8f, 1.25f, 3.1f, 4.8f, c->col, 0xb8b8b8, PAT_BUSWIN, 0);
        mbox(t, -1.15f, 1.5f, 4.8f, 1.15f, 2.6f, 4.85f, 0x2a3440, 0x2a3440);
        mbox(t, -0.9f, 2.7f, 4.8f, 0.9f, 3.0f, 4.86f, 0x101010, 0x101010);   /* destination board */
        mbox(t, -0.7f, 2.75f, 4.86f, 0.7f, 2.95f, 4.87f, 0xffa020, 0xffa020);
        mbox(t, -1.3f, 0, 3.0f, -1.1f, 0.9f, 4.0f, 0x141414, 0x141414);
        mbox(t, 1.1f, 0, 3.0f, 1.3f, 0.9f, 4.0f, 0x141414, 0x141414);
        mbox(t, -1.3f, 0, -4.0f, -1.1f, 0.9f, -3.0f, 0x141414, 0x141414);
        mbox(t, 1.1f, 0, -4.0f, 1.3f, 0.9f, -3.0f, 0x141414, 0x141414);
        if (lights) {
            glow(xf(t, -0.9f, 0.9f, 4.95f), 0.45f, 0x706040);
            glow(xf(t, 0.9f, 0.9f, 4.95f), 0.45f, 0x706040);
        }
        break;
    case CAR_TRUCK:
        mbox(t, -1.2f, 0.5f, 2.0f, 1.2f, 2.8f, 3.6f, c->col, c->col);
        mbox(t, -1.1f, 1.7f, 3.6f, 1.1f, 2.5f, 3.62f, 0x2a3440, 0x2a3440);
        mbox_pat(t, -1.25f, 0.6f, -3.6f, 1.25f, 3.4f, 1.9f, c->col2, 0xf0d040, PAT_STRIPES, 0xf0d040);
        mbox(t, -1.25f, 3.4f, -3.6f, 1.25f, 3.5f, 1.9f, 0xd02020, 0xd02020);
        mbox(t, -1.3f, 0, 2.4f, -1.1f, 1.0f, 3.3f, 0x141414, 0x141414);
        mbox(t, 1.1f, 0, 2.4f, 1.3f, 1.0f, 3.3f, 0x141414, 0x141414);
        mbox(t, -1.3f, 0, -3.0f, -1.1f, 1.0f, -1.8f, 0x141414, 0x141414);
        mbox(t, 1.1f, 0, -3.0f, 1.3f, 1.0f, -1.8f, 0x141414, 0x141414);
        mbox(t, -0.3f, 2.8f, 3.4f, 0.3f, 3.1f, 3.6f, 0xffd020, 0xffd020);
        if (lights) {
            glow(xf(t, -0.9f, 1.0f, 3.7f), 0.45f, 0x706040);
            glow(xf(t, 0.9f, 1.0f, 3.7f), 0.45f, 0x706040);
        }
        break;
    case CAR_AUTO:
        draw_auto(c->x, c->z, c->yaw, 0, 0, c->col, c->col2, 0x1a1a1a, 1, -1, lights);
        break;
    default: /* scooter with rider */
        mbox(t, -0.05f, 0, 0.55f, 0.05f, 0.4f, 0.85f, 0x141414, 0x141414);
        mbox(t, -0.05f, 0, -0.85f, 0.05f, 0.4f, -0.55f, 0x141414, 0x141414);
        mbox(t, -0.22f, 0.3f, -0.8f, 0.22f, 0.75f, 0.2f, c->col, c->col);
        mbox(t, -0.18f, 0.3f, 0.2f, 0.18f, 1.05f, 0.6f, c->col, c->col);
        mbox(t, -0.2f, 0.75f, -0.6f, 0.2f, 1.4f, -0.25f, 0x3a5a8a, 0x3a5a8a);
        mbox(t, -0.13f, 1.4f, -0.55f, 0.13f, 1.7f, -0.3f, 0xc02020, 0xc02020);   /* helmet */
        if (lights) glow(xf(t, 0, 0.9f, 0.7f), 0.3f, 0x706040);
        break;
    }
}

static void draw_cow(Cow *w)
{
    Xf T = make_xf(w->x, w->sitting ? -0.55f : 0, w->z, w->yaw, 0);
    Xf *t = &T;
    uint32_t c = 0xeeeae0, d = 0xd8d2c4;
    mbox(t, -0.36f, 0.72f, -0.85f, 0.36f, 1.28f, 0.8f, c, d);
    mbox(t, -0.2f, 1.28f, 0.35f, 0.2f, 1.45f, 0.65f, d, d);
    mbox(t, -0.17f, 0.95f, 0.8f, 0.17f, 1.3f, 1.25f, c, c);
    mbox(t, -0.12f, 0.9f, 1.15f, 0.12f, 1.08f, 1.32f, 0x3a3030, 0x3a3030);
    mbox(t, -0.24f, 1.25f, 0.9f, -0.16f, 1.5f, 0.98f, 0xe06a20, 0xe06a20);    /* painted horns */
    mbox(t, 0.16f, 1.25f, 0.9f, 0.24f, 1.5f, 0.98f, 0xe06a20, 0xe06a20);
    mbox(t, -0.38f, 0.95f, 0.72f, 0.38f, 1.08f, 0.82f, 0xffa020, 0xffa020);   /* marigold garland */
    mbox(t, -0.03f, 0.6f, -0.9f, 0.03f, 1.2f, -0.85f, d, d);                 /* tail */
    if (!w->sitting) {
        float sw = sinf(w->walk) * 0.12f;
        mbox(t, -0.3f, 0, -0.7f + sw, -0.16f, 0.75f, -0.55f + sw, d, d);
        mbox(t, 0.16f, 0, -0.7f - sw, 0.3f, 0.75f, -0.55f - sw, d, d);
        mbox(t, -0.3f, 0, 0.55f - sw, -0.16f, 0.75f, 0.7f - sw, d, d);
        mbox(t, 0.16f, 0, 0.55f + sw, 0.3f, 0.75f, 0.7f + sw, d, d);
    }
}

static void draw_person(float x, float z, float yaw, uint32_t cloth, int wave, int type)
{
    Xf T = make_xf(x, 0, z, yaw, 0);
    Xf *t = &T;
    uint32_t legs = type == PT_AUNTY ? cloth : 0x2a2a3a;
    mbox(t, -0.18f, 0, -0.12f, 0.18f, 0.85f, 0.12f, legs, legs);
    mbox(t, -0.22f, 0.85f, -0.14f, 0.22f, 1.45f, 0.14f, cloth, cloth);
    uint32_t hair = type == PT_TOURIST ? 0xd8b060 : 0x141414;
    mbox(t, -0.11f, 1.45f, -0.11f, 0.11f, 1.7f, 0.11f, 0x9a6a48, hair);
    if (type == PT_STAR) mbox(t, -0.12f, 1.55f, 0.1f, 0.12f, 1.62f, 0.13f, 0x050505, 0x050505);   /* shades */
    if (type == PT_AUNTY) mbox(t, 0.22f, 0.6f, -0.1f, 0.45f, 0.95f, 0.15f, 0xe0d0a0, 0xe0d0a0);     /* shopping bag */
    if (type == PT_OFFICE) mbox(t, -0.45f, 0.55f, -0.05f, -0.22f, 0.85f, 0.08f, 0x2a1a10, 0x2a1a10); /* briefcase */
    if (wave) {
        float a = sinf(tsec * 10) * 0.15f;
        mbox(t, 0.22f, 1.35f, -0.06f, 0.34f, 2.0f + a, 0.06f, cloth, 0x9a6a48);
    } else {
        mbox(t, 0.22f, 0.85f, -0.06f, 0.32f, 1.4f, 0.06f, cloth, cloth);
    }
}

static void draw_marker(float x, float y, float z, uint32_t col)
{
    float a = tsec * 2.5f;
    float bob = sinf(tsec * 3) * 0.15f;
    Xf T = make_xf(x, y + bob, z, a, 0);
    Xf *t = &T;
    V3 c1[8] = {
        xf(t, -0.35f, 0, -0.35f), xf(t, 0.35f, 0, -0.35f), xf(t, 0.35f, 0, 0.35f), xf(t, -0.35f, 0, 0.35f),
        xf(t, 0, -0.55f, 0), xf(t, 0, -0.55f, 0), xf(t, 0, -0.55f, 0), xf(t, 0, -0.55f, 0),
    };
    gfx_hex(c1, col, col, PAT_FLAT);
    V3 c2[8] = {
        xf(t, -0.35f, 0, -0.35f), xf(t, 0.35f, 0, -0.35f), xf(t, 0.35f, 0, 0.35f), xf(t, -0.35f, 0, 0.35f),
        xf(t, 0, 0.55f, 0), xf(t, 0, 0.55f, 0), xf(t, 0, 0.55f, 0), xf(t, 0, 0.55f, 0),
    };
    gfx_hex(c2, col_scale(col, 1.2f), col, PAT_FLAT);
    if (g_cam.night > 0.3f) glow(v3(x, y + bob, z), 0.9f, col_scale(col, 0.4f));
}

static void draw_beam(float x, float z, uint32_t col)
{
    float h = 40, w = 1.4f;
    float pulse = 0.75f + 0.25f * sinf(tsec * 5);
    uint32_t c = col_scale(col, pulse * 0.55f);
    gfx_quad(v3(x - w, 0, z), v3(x + w, 0, z), v3(x + w, h, z), v3(x - w, h, z), v3(0, 0, 1), c, PAT_GLOW, 0, 0, 0);
    gfx_quad(v3(x, 0, z - w), v3(x, 0, z + w), v3(x, h, z + w), v3(x, h, z - w), v3(1, 0, 0), c, PAT_GLOW, 0, 0, 0);
    /* ring on the ground */
    int i;
    for (i = 0; i < 12; i++) {
        float a0 = i * PI / 6 + tsec, a1 = a0 + PI / 12;
        float r = 5.0f;
        V3 p0 = v3(x + sinf(a0) * r, 0.15f, z + cosf(a0) * r);
        V3 p1 = v3(x + sinf(a1) * r, 0.15f, z + cosf(a1) * r);
        gfx_quad(p0, p1, v3(p1.x, 0.6f, p1.z), v3(p0.x, 0.6f, p0.z), v3(sinf(a0), 0, cosf(a0)), col, PAT_GLOW, 0, 0, 0);
    }
}

static void draw_garland(float x, float z)
{
    int i;
    float a = tsec * 2;
    float y = 1.3f + sinf(tsec * 2.5f + x) * 0.2f;
    for (i = 0; i < 10; i++) {
        float t = a + i * PI / 5;
        float px = x + sinf(t) * 0.55f, pz = z + cosf(t) * 0.55f;
        uint32_t c = (i & 1) ? 0xff9a10 : 0xffd020;
        gfx_box(px - 0.12f, y - 0.12f, pz - 0.12f, px + 0.12f, y + 0.12f, pz + 0.12f, c, PAT_FLAT);
    }
    glow(v3(x, y, z), 0.8f, 0x403010);
}

static void draw_nav_arrow(void)
{
    if (!ride.active) return;
    float dx = ride.dx - P.x, dz = ride.dz - P.z;
    float a = atan2f(dx, dz);
    float frac = ride.t_left / ride.t_total;
    uint32_t col = frac > 0.5f ? 0x40e040 : frac > 0.2f ? 0xf0d020 : 0xf03030;
    if (ride.t_left <= 0) col = 0xa02020;
    Xf T = make_xf(P.x, 2.6f + P.bounce + sinf(tsec * 4) * 0.08f, P.z, a, 0);
    V3 tip = xf(&T, 0, 0, 1.3f), l = xf(&T, -0.7f, 0, 0.3f), r = xf(&T, 0.7f, 0, 0.3f);
    V3 tipu = xf(&T, 0, 0.18f, 1.3f), lu = xf(&T, -0.7f, 0.18f, 0.3f), ru = xf(&T, 0.7f, 0.18f, 0.3f);
    gfx_tri(tipu, lu, ru, col, 1);
    gfx_tri(tip, l, r, col_scale(col, 0.6f), 1);
    gfx_quad(l, r, ru, lu, v3(0, 0, 0), col_scale(col, 0.7f), PAT_FLAT, 0, 0, 0);
    mbox(&T, -0.25f, 0, -0.8f, 0.25f, 0.18f, 0.3f, col, col_scale(col, 1.1f));
}

/* ============================================================ simulation */

static float max_speed(void)
{
    float m = 15.5f * (1.0f + 0.16f * up_engine);
    if (P.fuel <= 0) m = 4.0f;
    return m;
}

static void stunt(const char *name, int value)
{
    combo_n = (combo_t > 0) ? combo_n + 1 : 1;
    combo_t = 4.0f;
    float mult = 1.0f + 0.5f * (combo_n - 1 > 4 ? 4 : combo_n - 1);
    char b[48];
    int v;
    if (ride.active) {
        const PType *pt = &ptypes[ride.type];
        if (pt->thrill > 0) {
            v = (int)(value * mult * (1.0f + pt->thrill));
            ride.tipjar += v;
            ride.mood = clampf(ride.mood + 6 * pt->thrill, 0, 100);
            if (irand(3) == 0) say(pt->stunt[irand(2)], 0xffffff);
        } else if (pt->thrill < 0) {
            v = 0;
            ride.mood = clampf(ride.mood - 12, 0, 100);
            say(pt->stunt[irand(2)], 0xffa0a0);
        } else {
            v = (int)(value * mult * 0.5f);
            ride.tipjar += v;
        }
        if (v > 0) snprintf(b, sizeof(b), "%s +%d TIP", name, v);
        else snprintf(b, sizeof(b), "%s", name);
    } else {
        v = (int)(value * mult * 0.5f);
        earn(v);
        snprintf(b, sizeof(b), "%s +Rs %d", name, v);
    }
    popup(b, 0xffe060, 1);
    if (combo_n > 1) {
        snprintf(b, sizeof(b), "COMBO x%.1f", mult);
        popup(b, 0xff8040, 0);
    }
}

static void crash_event(float impact, const char *what)
{
    shake = clampf(impact * 0.08f, 0.2f, 1.0f);
    g_rumble = fmaxf(g_rumble, clampf(impact * 0.1f, 0.35f, 1.0f));
    audio_sfx(SFX_CRASH, clampf(impact / 10.0f, 0.3f, 1.0f));
    combo_n = 0;
    combo_t = 0;
    if (ride.active) {
        const PType *pt = &ptypes[ride.type];
        ride.mood -= impact * 2.0f * pt->bump;
        say(pt->crash[irand(2)], 0xffa0a0);
    }
    if (what) popup(what, 0xff6040, 0);
}

static void end_ride_fail(const char *why)
{
    char b[64];
    snprintf(b, sizeof(b), "%s", why);
    show_banner("Passenger left! No fare.");
    say(b, 0xff8080);
    audio_sfx(SFX_FAIL, 0.8f);
    ride.active = 0;
}

static void start_ride(int wi)
{
    Waiter *w = &waiters[wi];
    memset(&ride, 0, sizeof(ride));
    ride.active = 1;
    ride.type = w->type;
    /* destination: some distance away */
    float dx, dz, yaw;
    int lot, tries = 0;
    for (;;) {
        lot = world_sidewalk_spot(&grng, &dx, &dz, &yaw);
        float d = fabsf(dx - P.x) + fabsf(dz - P.z);
        tries++;
        if ((d > 180 && d < 650) || tries > 50) { ride.dist = d; break; }
    }
    ride.dx = dx; ride.dz = dz; ride.lot = lot;
    const PType *pt = &ptypes[ride.type];
    ride.t_total = ride.t_left = 14.0f + ride.dist / 8.5f * pt->time;
    ride.fare = (25 + ride.dist * 0.12f) * pt->pay;
    if ((tod >= 9 && tod < 10.5f) || (tod >= 18 && tod < 19.5f)) ride.fare *= 1.5f;   /* rush hour */
    if (rain > 0.3f) ride.fare *= 1.3f;
    ride.mood = 100;
    ride.nag_t = 12;
    say_fmt(pt->hail[irand(2)], world_place_name(lot), 0xffffff);
    audio_sfx(SFX_PICKUP, 0.7f);
    w->active = 0;
}

static void finish_ride(void)
{
    const PType *pt = &ptypes[ride.type];
    float moodf = clampf(ride.mood / 100.0f, 0, 1);
    int fare = (int)(ride.fare * (0.5f + 0.5f * moodf));
    int ttip = ride.t_left > 0 ? (int)(ride.t_left * 1.5f * pt->pay * moodf) : 0;
    int stip = (int)(ride.tipjar * moodf);
    int total = fare + ttip + stip;
    earn(total);
    rides_today++;
    total_rides++;
    if (total > best_fare_today) best_fare_today = total;
    int stars = 1 + (int)(moodf * 3.0f + (ride.t_left > 0 ? 1.0f : 0.0f));
    if (stars > 5) stars = 5;
    char b[48], s[8];
    int i;
    for (i = 0; i < 5; i++) s[i] = i < stars ? '*' : '.';
    s[5] = 0;
    snprintf(b, sizeof(b), "+Rs %d  %s", total, s);
    popup(b, 0x60ff60, 1);
    snprintf(b, sizeof(b), "Fare %d  Time tip %d  Stunt tip %d", fare, ttip, stip);
    popup(b, 0xd0ffd0, 0);
    say(stars >= 4 ? pt->happy[irand(2)] : "Hmm. Theek hai.", 0xa0ffa0);
    audio_sfx(SFX_CASH, 0.9f);
    ride.active = 0;
}

static void update_player(float dt)
{
    Auto *a = &P;
    float hx = sinf(a->yaw), hz = cosf(a->yaw);
    float rx = hz, rz = -hx;
    float fwd = a->vx * hx + a->vz * hz;
    float lat = a->vx * rx + a->vz * rz;

    if (a->tipped) {
        a->tip_t -= dt;
        fwd *= expf(-3 * dt);
        lat *= expf(-3 * dt);
        a->lean = lerpf(a->lean, a->lean > 0 ? 1.45f : -1.45f, clampf(dt * 8, 0, 1));
        if (a->tip_t <= 0) {
            a->tipped = 0;
            a->lean = 0;
            a->two_t = 0;
            popup("Back on 3 wheels!", 0xffffff, 0);
        }
        a->vx = hx * fwd + rx * lat;
        a->vz = hz * fwd + rz * lat;
        a->x += a->vx * dt;
        a->z += a->vz * dt;
        return;
    }

    int mat = world_ground_mat(a->x + hx * 1.1f, a->z + hz * 1.1f);
    float surf = 1.0f, grip = 9.0f + up_handling * 3.0f;
    if (mat == M_GRASS || mat == M_GRASS2 || mat == M_FIELD || mat == M_FIELD2 || mat == M_DIRT || mat == M_DIRT2 || mat == M_PITCH) surf = 0.75f;
    if (mat == M_SAND || mat == M_SAND2) { surf = 0.55f; grip *= 0.6f; }
    if (mat == M_WATER || mat == M_WATER2) { surf = 0.25f; }
    if (rain > 0.3f) grip *= 0.75f;

    float thr = cur.rt;
    float brk = cur.lt;
    float vmax = max_speed() * surf;
    float accel = 8.0f * (1.0f + 0.12f * up_engine);
    if (thr > 0.02f && a->fuel > 0) {
        if (fwd < vmax) fwd += accel * thr * (1.0f - clampf(fwd / vmax, 0, 1) * 0.85f) * dt;
    } else if (thr > 0.02f && a->fuel <= 0) {
        if (fwd < vmax) fwd += 1.5f * thr * dt;
    }
    if (brk > 0.02f) {
        if (fwd > 0.3f) fwd -= 15.0f * brk * dt;
        else if (fwd > -4.5f) fwd -= 4.0f * brk * dt;
    }
    /* drag + rolling resistance */
    fwd -= fwd * 0.22f * dt;
    if (fabsf(fwd) > vmax * 1.05f) fwd -= (fwd - (fwd > 0 ? vmax : -vmax)) * 2.0f * dt;
    if (thr < 0.02f && brk < 0.02f) {
        float rr2 = 1.2f * dt;
        if (fabsf(fwd) < rr2) fwd = 0; else fwd -= rr2 * (fwd > 0 ? 1 : -1);
    }
    int hb = cur.b;
    if (hb) {
        fwd -= fwd * 0.9f * dt;
        grip = 1.6f;
    }
    lat *= expf(-grip * dt);
    if (hb && fabsf(lat) > 3.5f && fabsf(fwd) > 6) {
        a->drift_t += dt;
        if (a->drift_t > 1.0f) { stunt("DRIFT KING!", 20); a->drift_t = -1.5f; }
    } else if (a->drift_t > 0) a->drift_t = 0;
    else if (a->drift_t < 0) a->drift_t = fminf(0, a->drift_t + dt);

    /* steering */
    a->steer = lerpf(a->steer, cur.lx, clampf(dt * 10, 0, 1));
    float spd = fabsf(fwd);
    float ymax = (1.9f + up_handling * 0.25f) / (1.0f + spd / 12.0f);
    float yr = a->steer * ymax * clampf(spd / 2.5f, 0, 1) * (fwd >= 0 ? 1 : -1);
    if (hb) yr *= 1.35f;
    a->yawrate = yr;
    a->yaw = wrap_pi(a->yaw + yr * dt);
    a->fwd = fwd;

    float nhx = sinf(a->yaw), nhz = cosf(a->yaw);
    float nrx = nhz, nrz = -nhx;
    a->vx = nhx * fwd + nrx * lat;
    a->vz = nhz * fwd + nrz * lat;

    /* lean & two-wheeling */
    float latacc = fwd * yr;
    float target = clampf(latacc / 13.0f, -1, 1) * 0.2f;
    if (fabsf(latacc) > 10.5f && spd > 8) {
        a->two_t += dt;
        target = (latacc > 0 ? 1 : -1) * 0.42f;
        if (a->two_t > 0.6f && ((int)((a->two_t - dt) * 2) != (int)(a->two_t * 2))) stunt("TWO WHEELS!", 15);
        if (a->two_t > 2.6f) {
            a->tipped = 1;
            a->tip_t = 2.5f;
            crash_event(12, "TIPPED OVER! Rs -30 repair");
            earn(-30);
            if (ride.active) ride.mood -= 20;
        }
    } else a->two_t = 0;
    a->leanv += ((target - a->lean) * 60.0f - a->leanv * 9.0f) * dt;
    a->lean += a->leanv * dt;

    /* bumps */
    a->bump_cd -= dt;
    a->bouncev -= 30.0f * dt;
    a->bounce += a->bouncev * dt;
    if (a->bounce < 0) { a->bounce = 0; a->bouncev = 0; }
    if ((mat == M_POTHOLE || mat == M_BUMPY || mat == M_BUMPB) && spd > 5 && a->bump_cd <= 0) {
        a->bump_cd = 0.6f;
        a->bouncev = spd * (mat == M_POTHOLE ? 0.18f : 0.28f);
        audio_sfx(SFX_BUMP, clampf(spd / 14, 0.3f, 1.0f));
        shake = fmaxf(shake, 0.25f);
        g_rumble = fmaxf(g_rumble, 0.3f);
        if (spd > 12 && mat != M_POTHOLE) stunt("AIRTIME!", 12);
        if (ride.active) {
            float pen = (spd - 5) * 0.9f * ptypes[ride.type].bump / (1.0f + up_shocks * 0.8f);
            ride.mood -= pen;
            if (ptypes[ride.type].bump > 1.5f && irand(2) == 0) say("Ouch! Gaddha dekho, beta!", 0xffa0a0);
        }
        if (mat == M_POTHOLE) popup("POTHOLE!", 0xffa060, 0);
    }

    /* fuel */
    float use = (0.08f + thr * 0.42f) * (up_tank ? (up_tank == 1 ? 0.7f : 0.5f) : 1.0f);
    float before = a->fuel;
    a->fuel = clampf(a->fuel - use * dt, 0, 100);
    if (before >= 20 && a->fuel < 20) { popup("CNG LOW! Find a pump (blue P)", 0xff8040, 0); audio_sfx(SFX_FAIL, 0.4f); }
    if (before > 0 && a->fuel <= 0) show_banner("CNG khatam! Crawl to a pump!");

    /* integrate + collide */
    float ox = a->x, oz = a->z;
    a->x += a->vx * dt;
    a->z += a->vz * dt;
    float nx = 0, nz = 0;
    if (world_collide(&a->x, &a->z, 0.85f, &nx, &nz)) {
        float vn = a->vx * nx + a->vz * nz;
        if (vn < 0) {
            a->vx -= nx * vn * 1.35f;
            a->vz -= nz * vn * 1.35f;
            a->vx *= 0.7f;
            a->vz *= 0.7f;
            if (-vn > 4) {
                crash_event(-vn, -vn > 9 ? "SMASH!" : "Bonk!");
                if (-vn > 9) earn(-10);
            }
        }
    }
    (void)ox; (void)oz;
}

static void update_cars(float dt)
{
    int i, k;
    for (i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        float dxv = (float)DX[c->dir], dzv = (float)DZ[c->dir];
        float rxv = dzv, rzv = -dxv;
        /* obstacle detection */
        float block = 1e9f;
        int blocked_by_player = 0;
        if (c->ghost <= 0) {
            float ox = P.x - c->x, oz = P.z - c->z;
            float al = ox * dxv + oz * dzv, la = ox * rxv + oz * rzv;
            if (al > 0 && al < 12 + c->half && fabsf(la) < 2.2f) { block = al; blocked_by_player = 1; }
            for (k = 0; k < NCARS; k++) {
                if (k == i) continue;
                Car *o = &cars[k];
                ox = o->x - c->x; oz = o->z - c->z;
                if (fabsf(ox) > 20 || fabsf(oz) > 20) continue;
                al = ox * dxv + oz * dzv; la = ox * rxv + oz * rzv;
                if (al > 0 && al < 9 + c->half + o->half && fabsf(la) < 2.0f && al < block) { block = al; blocked_by_player = 0; }
            }
            for (k = 0; k < NCOWS; k++) {
                Cow *w = &cows[k];
                ox = w->x - c->x; oz = w->z - c->z;
                if (fabsf(ox) > 20 || fabsf(oz) > 20) continue;
                al = ox * dxv + oz * dzv; la = ox * rxv + oz * rzv;
                if (al > 0 && al < 9 + c->half && fabsf(la) < 2.2f && al < block) { block = al; blocked_by_player = 0; }
            }
        } else c->ghost -= dt;

        float target = c->maxspd;
        if (block < 1e8f) {
            float gap = block - c->half - 2.5f;
            target = gap < 0.5f ? 0 : fminf(target, gap * 1.2f);
        }
        if (c->hit_cd > 0) { c->hit_cd -= dt; target = 0; }
        c->speed += clampf(target - c->speed, -12 * dt, 4 * dt);
        if (c->speed < 0.3f && target < 0.5f) {
            c->stuck += dt;
            if (blocked_by_player && c->honk_cd <= 0) {
                float dd = fabsf(P.x - c->x) + fabsf(P.z - c->z);
                audio_sfx(SFX_FARHORN, clampf(1.0f - dd / 40.0f, 0.1f, 0.6f));
                c->honk_cd = 1.5f + frand() * 2;
            }
            if (c->stuck > 7 && !blocked_by_player) { c->ghost = 2.5f; c->stuck = 0; }
        } else c->stuck = 0;
        c->honk_cd -= dt;
        c->nm_cd -= dt;

        c->s += c->speed * dt;
        if (c->s >= CELL) {
            c->s -= CELL;
            c->ni += DX[c->dir];
            c->nj += DZ[c->dir];
            int opts[3], no = 0, d;
            int cand[3] = { c->dir, (c->dir + 1) & 3, (c->dir + 3) & 3 };
            for (d = 0; d < 3; d++) {
                int ti = c->ni + DX[cand[d]], tj = c->nj + DZ[cand[d]];
                if (ti < 0 || tj < 0 || ti > NB || tj > NB) continue;
                opts[no++] = cand[d];
                if (d == 0) opts[no++] = cand[d];   /* prefer straight */
                if (no >= 3) break;
            }
            if (no == 0) c->dir = (c->dir + 2) & 3;
            else c->dir = opts[irand(no)];
        }
        float lx = -DZ[c->dir] * 3.0f, lz = DX[c->dir] * 3.0f;
        float tx = node_pos(c->ni) + DX[c->dir] * c->s + lx;
        float tz = node_pos(c->nj) + DZ[c->dir] * c->s + lz;
        float k2 = clampf(dt * 3.5f, 0, 1);
        float mx = (tx - c->x) * k2, mz = (tz - c->z) * k2;
        c->x += mx; c->z += mz;
        float ty = atan2f((float)DX[c->dir], (float)DZ[c->dir]);
        c->yaw = wrap_pi(c->yaw + wrap_pi(ty - c->yaw) * clampf(dt * 4, 0, 1));

        /* far away & stuck/behind: recycle to keep traffic near the player */
        float pdx = c->x - P.x, pdz = c->z - P.z;
        if (pdx * pdx + pdz * pdz > 230 * 230) car_place(c);

        /* collision with the player (capsule vs circle) */
        float sx = sinf(c->yaw), sz = cosf(c->yaw);
        float ax = P.x - c->x, az = P.z - c->z;
        float al = clampf(ax * sx + az * sz, -c->half + c->rad * 0.5f, c->half - c->rad * 0.5f);
        float qx = c->x + sx * al, qz = c->z + sz * al;
        float ddx = P.x - qx, ddz = P.z - qz;
        float d2 = ddx * ddx + ddz * ddz;
        float rsum = c->rad + 0.8f;
        if (d2 < rsum * rsum && !P.tipped) {
            float d = sqrtf(d2) + 1e-4f;
            float nx = ddx / d, nz = ddz / d;
            P.x = qx + nx * rsum;
            P.z = qz + nz * rsum;
            float cvx = sx * c->speed, cvz = sz * c->speed;
            float rv = (P.vx - cvx) * nx + (P.vz - cvz) * nz;
            if (rv < 0) {
                P.vx -= nx * rv * 1.3f;
                P.vz -= nz * rv * 1.3f;
                if (-rv > 3 && c->hit_cd <= 0) {
                    crash_event(-rv, c->type == CAR_BUS ? "BUS! Rs -25 dent" : "CRASH! Rs -15 dent");
                    earn(c->type == CAR_BUS ? -25 : -15);
                    audio_sfx(SFX_FARHORN, 0.8f);
                }
                c->hit_cd = 1.2f;
                c->nm_cd = 3;
            }
        } else if (d2 < (rsum + 1.3f) * (rsum + 1.3f) && c->nm_cd <= 0 && sqrtf(P.vx * P.vx + P.vz * P.vz) > 9.5f) {
            c->nm_cd = 4;
            audio_sfx(SFX_WHOOSH, 0.7f);
            stunt(c->type == CAR_BUS ? "BUS NEAR MISS!" : "NEAR MISS!", c->type == CAR_BUS ? 18 : 10);
        }
    }
}

static void update_cows(float dt)
{
    int i;
    float horn_r = 14 + up_horn * 8;
    for (i = 0; i < NCOWS; i++) {
        Cow *w = &cows[i];
        float pdx = w->x - P.x, pdz = w->z - P.z;
        float pd2 = pdx * pdx + pdz * pdz;
        if (P.horn_t > 0 && pd2 < horn_r * horn_r) {
            if (!w->sitting && w->flee <= 0) {
                w->flee = 2.5f;
                float d = sqrtf(pd2) + 0.01f;
                w->tx = w->x + pdx / d * 10;
                w->tz = w->z + pdz / d * 10;
            } else if (w->sitting && irand(120) == 0) {
                w->sitting = 0;
                popup("The cow got up!", 0xffffff, 0);
            }
        }
        float spd = 0;
        if (w->flee > 0) { w->flee -= dt; spd = 3.5f; }
        else if (!w->sitting) {
            w->timer -= dt;
            if (w->timer <= 0) {
                w->timer = 3 + frand() * 6;
                if (irand(10) == 0) w->sitting = 1;
                else cow_new_target(w);
            }
            spd = 0.8f;
        } else {
            w->timer -= dt;
            if (w->timer <= 0) { w->timer = 10 + frand() * 20; if (irand(3) == 0) w->sitting = 0; }
        }
        if (spd > 0) {
            float tx = w->tx - w->x, tz = w->tz - w->z;
            float d = sqrtf(tx * tx + tz * tz);
            if (d > 0.5f) {
                float ty = atan2f(tx, tz);
                w->yaw = wrap_pi(w->yaw + wrap_pi(ty - w->yaw) * clampf(dt * 3, 0, 1));
                float nx = w->x + sinf(w->yaw) * spd * dt, nz = w->z + cosf(w->yaw) * spd * dt;
                if (!world_solid_at(nx, nz, 0.8f)) { w->x = nx; w->z = nz; w->walk += dt * spd * 4; }
                else cow_new_target(w);
            }
        }
        /* collision with player */
        w->hit_cd -= dt;
        w->dodge_cd -= dt;
        float r = 1.5f;
        if (pd2 < r * r && !P.tipped) {
            float d = sqrtf(pd2) + 1e-4f;
            float nx = -pdx / d, nz = -pdz / d;
            P.x = w->x + nx * r;
            P.z = w->z + nz * r;
            float vn = P.vx * -nx + P.vz * -nz;
            if (vn > 0) {
                P.vx += nx * vn * 1.4f;
                P.vz += nz * vn * 1.4f;
                if (vn > 2.5f && w->hit_cd <= 0) {
                    w->hit_cd = 2;
                    crash_event(vn, "HOLY COW! Rs -50");
                    earn(-50);
                    cows_today++;
                    total_cows++;
                    audio_sfx(SFX_MOO, 1.0f);
                    if (ride.active) ride.mood -= 15;
                    w->sitting = 0;
                    w->flee = 2;
                    w->tx = w->x - nx * 8;
                    w->tz = w->z - nz * 8;
                }
            }
        } else if (pd2 < 3.2f * 3.2f && w->dodge_cd <= 0 && sqrtf(P.vx * P.vx + P.vz * P.vz) > 9) {
            w->dodge_cd = 5;
            stunt("COW DODGE!", 15);
            if (irand(2) == 0) audio_sfx(SFX_MOO, 0.5f);
        }
        if (pd2 > 220 * 220) {
            /* relocate far cows near the player so the streets stay lively */
            int ni = (int)(P.x / CELL) + irand(9) - 4, nj = (int)(P.z / CELL) + irand(9) - 4;
            if (ni < 0) ni = 0;
            if (ni > NB) ni = NB;
            if (nj < 0) nj = 0;
            if (nj > NB - 1) nj = NB - 1;
            float x = node_pos(ni) + (frand() - 0.5f) * 6, z = nj * CELL + ROADW + frand() * (CELL - ROADW);
            float dx = x - P.x, dz = z - P.z;
            if (dx * dx + dz * dz > 120 * 120) { w->x = x; w->z = z; cow_new_target(w); }
        }
    }
}

static int near_lot_type(int type, float maxd)
{
    int li = world_lot_at(P.x, P.z);
    if (li >= 0 && g_lots[li].type == type) return li;
    /* also allow standing on the road right next to it */
    int di, dj;
    for (dj = -1; dj <= 1; dj++)
        for (di = -1; di <= 1; di++) {
            int l2 = world_lot_at(P.x + di * maxd, P.z + dj * maxd);
            if (l2 >= 0 && g_lots[l2].type == type) return l2;
        }
    return -1;
}

static int action_kind;   /* 0 none, 1 pickup, 2 drop, 3 fuel, 4 garage */
static int fuel_cost(void) { return (int)((100 - P.fuel) * 0.6f) + 5; }

static void update_actions(void)
{
    float spd = sqrtf(P.vx * P.vx + P.vz * P.vz);
    action_kind = 0;
    ride_offer = -1;
    int i;
    if (!ride.active) {
        float best = 7.5f * 7.5f;
        for (i = 0; i < NWAIT; i++) {
            if (!waiters[i].active) continue;
            float dx = waiters[i].x - P.x, dz = waiters[i].z - P.z;
            float d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; ride_offer = i; }
        }
        if (ride_offer >= 0 && spd < 4) action_kind = 1;
    } else {
        float dx = ride.dx - P.x, dz = ride.dz - P.z;
        if (dx * dx + dz * dz < 8 * 8 && spd < 4) action_kind = 2;
    }
    if (!action_kind && spd < 3 && near_lot_type(L_PUMP, 4) >= 0 && P.fuel < 98) action_kind = 3;
    if (!action_kind && spd < 3 && near_lot_type(L_GARAGE, 4) >= 0) action_kind = 4;

    if (PRESSED(a)) {
        switch (action_kind) {
        case 1: start_ride(ride_offer); spawn_waiter(ride_offer); break;
        case 2: finish_ride(); break;
        case 3: {
            int c = fuel_cost();
            if (money >= c) {
                earn(-c);
                P.fuel = 100;
                audio_sfx(SFX_FILL, 0.8f);
                popup("Tank full! Chalo!", 0x80c0ff, 0);
            } else popup("Not enough money!", 0xff6060, 0);
            break;
        }
        case 4: state = ST_SHOP; menu_sel = 0; audio_sfx(SFX_MENU, 0.6f); break;
        }
    }
}

static void update_ride(float dt)
{
    if (!ride.active) return;
    const PType *pt = &ptypes[ride.type];
    ride.t_left -= dt;
    ride.nag_t -= dt;
    float spd = sqrtf(P.vx * P.vx + P.vz * P.vz);
    if (ride.t_left < 0) {
        ride.mood -= 2.5f * dt;
        if (ride.nag_t <= 0) { say(pt->hurry[irand(2)], 0xffd0a0); ride.nag_t = 7; }
    } else if (ride.nag_t <= 0) {
        if (ride.type == PT_OFFICE || ride.type == PT_STAR || (ride.type == PT_COLLEGE && spd < 7)) say(pt->hurry[irand(2)], 0xffd0a0);
        ride.nag_t = 10 + frand() * 6;
    }
    if (ride.type == PT_COLLEGE && spd < 4 && ride.t_left > 0) ride.mood -= 0.6f * dt;
    ride.mood = clampf(ride.mood, 0, 100);
    if (ride.mood <= 0) end_ride_fail("Bas! Yahin utaro! (Stop here!)");
}

static void update_weather(float dt)
{
    rain_timer -= dt;
    if (rain_timer <= 0) {
        if (rain_target > 0) { rain_target = 0; rain_timer = 150 + frand() * 250; }
        else {
            rain_target = 0.6f + frand() * 0.4f;
            rain_timer = 50 + frand() * 60;
            show_banner("MONSOON! Fares +30%");
        }
    }
    rain += clampf(rain_target - rain, -dt * 0.15f, dt * 0.15f);
    audio_rain(rain);
}

static void end_of_day(void)
{
    state = ST_DAYEND;
    menu_sel = 0;
    audio_sfx(SFX_FANFARE, 0.7f);
}

static int rent_due(void) { return 250 + 150 * (day - 1); }

static void update_play(float dt)
{
    tsec += dt;
    tod += dt / SEC_PER_HOUR;
    if (tod >= DAY_END) { end_of_day(); return; }

    float prev_tod = tod - dt / SEC_PER_HOUR;
    if (prev_tod < 9 && tod >= 9) show_banner("RUSH HOUR! Fares x1.5");
    if (prev_tod < 18 && tod >= 18) show_banner("EVENING RUSH! Fares x1.5");
    if (prev_tod < 20 && tod >= 20) show_banner("2 hours left in the shift");

    if (PRESSED(start)) { state = ST_PAUSE; menu_sel = 0; audio_sfx(SFX_MENU, 0.6f); return; }
    if (PRESSED(back)) show_map = !show_map;
    if (PRESSED(y)) cam_mode = (cam_mode + 1) % 3;
    if (PRESSED(rb)) { radio = (radio + 1) % 3; audio_music(radio);
        popup(radio == 0 ? "Radio OFF" : radio == 1 ? "Radio: Filmi Sitar FM" : "Radio: Bhangra Beats", 0xc0c0ff, 0); }
    if (PRESSED(lb)) { radio = (radio + 2) % 3; audio_music(radio);
        popup(radio == 0 ? "Radio OFF" : radio == 1 ? "Radio: Filmi Sitar FM" : "Radio: Bhangra Beats", 0xc0c0ff, 0); }

    /* horn */
    if (cur.x) P.horn_t = 0.3f; else P.horn_t -= dt;
    audio_horn(cur.x, up_horn);

    update_player(dt);
    update_cars(dt);
    update_cows(dt);
    update_actions();
    update_ride(dt);
    update_weather(dt);

    /* garlands */
    int i;
    for (i = 0; i < NGARL; i++) {
        if (garl[i].got) continue;
        float dx = garl[i].x - P.x, dz = garl[i].z - P.z;
        if (dx * dx + dz * dz < 2.6f * 2.6f) {
            garl[i].got = 1;
            garl_got++;
            earn(25);
            char b[48];
            snprintf(b, sizeof(b), "Marigold garland %d/%d  +Rs 25", garl_got, NGARL);
            popup(b, 0xffb030, 0);
            audio_sfx(SFX_GARLAND, 0.8f);
            if (garl_got == NGARL) { show_banner("ALL GARLANDS! +Rs 2000"); earn(2000); }
        }
    }

    /* recycle passengers that are far away so there is always someone nearby */
    for (i = 0; i < NWAIT; i++) {
        float dx = waiters[i].x - P.x, dz = waiters[i].z - P.z;
        if (!waiters[i].active || dx * dx + dz * dz > 330 * 330) spawn_waiter(i);
    }

    /* tutorial hints for the first ride */
    tut_t += dt;
    if (tut_step == 0 && ride.active) tut_step = 1;
    if (tut_step == 1 && !ride.active) { tut_step = 2; tut_t = 0; }
    if (tut_step == 2 && tut_t > 12) tut_step = 3;

    if (combo_t > 0) { combo_t -= dt; if (combo_t <= 0) combo_n = 0; }
    shake = fmaxf(0, shake - dt * 2);
    g_rumble = fmaxf(0, g_rumble - dt * 2.5f);
    if (P.two_t > 0) g_rumble = fmaxf(g_rumble, 0.15f);

    float spd = sqrtf(P.vx * P.vx + P.vz * P.vz);
    audio_engine(clampf(spd / 20.0f, 0, 1), cur.rt, 1);
}

/* ============================================================ camera */

static float cam_x, cam_y, cam_z, cam_init;
static float look_off;

static void update_camera(float dt, int title)
{
    if (title) {
        float a = tsec * 0.08f;
        float cx = 9 * CELL + 30, cz = 4 * CELL + 30;
        V3 pos = v3(cx + sinf(a) * 55, 22 + sinf(tsec * 0.13f) * 6, cz + cosf(a) * 55);
        float yaw = atan2f(cx - pos.x, cz - pos.z);
        gfx_set_camera(pos, yaw, -0.25f, 75);
        return;
    }
    float hx = sinf(P.yaw), hz = cosf(P.yaw);
    look_off = lerpf(look_off, cur.rx * 1.6f, clampf(dt * 6, 0, 1));
    if (cam_mode == 2) {
        V3 pos = v3(P.x + hx * 0.25f, 1.45f + P.bounce, P.z + hz * 0.25f);
        gfx_set_camera(pos, P.yaw + look_off, -0.06f + cur.ry * 0.3f, 80);
        cam_x = pos.x; cam_y = pos.y; cam_z = pos.z;
        return;
    }
    float dist = cam_mode == 0 ? 6.8f : 11.0f;
    float hgt = cam_mode == 0 ? 3.3f : 5.5f;
    float ya = P.yaw + look_off;
    float tx = P.x - sinf(ya) * dist, tz = P.z - cosf(ya) * dist, ty = hgt;
    /* keep camera out of buildings */
    int s;
    float bx = P.x, bz = P.z;
    for (s = 1; s <= 12; s++) {
        float f = s / 12.0f;
        float px = P.x + (tx - P.x) * f, pz = P.z + (tz - P.z) * f;
        if (world_solid_at(px, pz, 0.4f)) break;
        bx = px; bz = pz;
    }
    tx = bx; tz = bz;
    if (!cam_init) { cam_x = tx; cam_y = ty; cam_z = tz; cam_init = 1; }
    float k = clampf(dt * 7, 0, 1);
    cam_x = lerpf(cam_x, tx, k);
    cam_y = lerpf(cam_y, ty, k);
    cam_z = lerpf(cam_z, tz, k);
    float sx = 0, sy = 0;
    if (shake > 0) { sx = (frand() - 0.5f) * shake * 0.6f; sy = (frand() - 0.5f) * shake * 0.6f; }
    V3 pos = v3(cam_x + sx, cam_y + sy, cam_z);
    V3 look = v3(P.x + hx * 4.0f, 1.0f, P.z + hz * 4.0f);
    V3 d = v3sub(look, pos);
    float yaw = atan2f(d.x, d.z);
    float pitch = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) + cur.ry * 0.3f;
    float spd = sqrtf(P.vx * P.vx + P.vz * P.vz);
    gfx_set_camera(pos, yaw, pitch, 72 + spd * 0.6f);
}

/* ============================================================ scene */

static void auto_colors(uint32_t *b, uint32_t *c, uint32_t *t)
{
    if (paint == 5) {
        float h = tsec * 2;
        int r = (int)(127 + 127 * sinf(h)), g = (int)(127 + 127 * sinf(h + 2.1f)), bl = (int)(127 + 127 * sinf(h + 4.2f));
        *b = (uint32_t)((r << 16) | (g << 8) | bl);
        *c = (uint32_t)((bl << 16) | (r << 8) | g);
        *t = 0x101010;
        return;
    }
    *b = paints[paint].body;
    *c = paints[paint].canopy;
    *t = paints[paint].trim;
}

static void draw_scene(int title)
{
    int i;
    int night_lights = g_cam.night > 0.3f;
    gfx_clear_sky();
    world_draw_ground(P.x, P.z, P.yaw, !title && night_lights);
    world_draw_lots();

    for (i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        if (!visible(c->x, c->z, c->half + 2)) continue;
        shadow(c->x, c->z, c->yaw, c->rad + 0.15f, c->half + 0.2f);
        draw_car(c, night_lights);
    }
    for (i = 0; i < NCOWS; i++) {
        if (!visible(cows[i].x, cows[i].z, 2)) continue;
        shadow(cows[i].x, cows[i].z, cows[i].yaw, 0.5f, 1.0f);
        draw_cow(&cows[i]);
    }
    if (!title) {
        for (i = 0; i < NWAIT; i++) {
            Waiter *w = &waiters[i];
            if (!w->active || !visible(w->x, w->z, 3)) continue;
            float dx = P.x - w->x, dz = P.z - w->z;
            int near = dx * dx + dz * dz < 40 * 40;
            float yaw = near ? atan2f(dx, dz) : w->yaw;
            draw_person(w->x, w->z, yaw, ptypes[w->type].cloth, near, w->type);
            draw_marker(w->x, 2.6f, w->z, ptypes[w->type].marker);
        }
        for (i = 0; i < NGARL; i++)
            if (!garl[i].got && visible(garl[i].x, garl[i].z, 2)) draw_garland(garl[i].x, garl[i].z);

        if (cam_mode != 2) {
            uint32_t b, c, t;
            auto_colors(&b, &c, &t);
            float lift = P.bounce + fabsf(sinf(P.lean)) * 0.55f;
            shadow(P.x, P.z, P.yaw, 0.8f, 1.5f);
            draw_auto(P.x, P.z, P.yaw, P.lean, lift, b, c, t, 1, ride.active ? ride.type : -1, night_lights);
            if (paint == 5 && night_lights) {
                glow(v3(P.x, 1.9f + lift, P.z), 1.4f, col_scale(b, 0.35f));
            }
            draw_nav_arrow();
        }
        if (ride.active && visible(ride.dx, ride.dz, 8)) draw_beam(ride.dx, ride.dz, 0xff5020);
    }
    world_draw_lamps();
}

/* ============================================================ HUD */

static void button_icon(int x, int y, char b)
{
    if (g_kbd_prompts && b == 'A') {     /* keyboard: an "E" key cap */
        gfx_rect(x - 5, y - 5, 11, 11, 0x505058);
        gfx_rect(x - 4, y - 4, 9, 8, 0x8a8a94);
        gfx_text(x - 3, y - 4, "E", 0xffffff);
        return;
    }
    uint32_t c = b == 'A' ? 0x30b030 : b == 'B' ? 0xd03030 : b == 'X' ? 0x3060e0 : 0xe0b020;
    int i, j;
    for (j = -5; j <= 5; j++)
        for (i = -5; i <= 5; i++)
            if (i * i + j * j <= 26) gfx_pset(x + i, y + j, c);
    char s[2] = { b, 0 };
    gfx_text(x - 3, y - 4, s, 0xffffff);
}

static void text_center(int y, const char *s, uint32_t col, int scale)
{
    int w = gfx_text_width(s, scale);
    if (scale == 1) gfx_text_shadow((SW - w) / 2, y, s, col);
    else {
        gfx_text_big((SW - w) / 2 + scale, y + scale, s, 0x000000, scale);
        gfx_text_big((SW - w) / 2, y, s, col, scale);
    }
}

static uint32_t map_color(int m)
{
    switch (m) {
    case M_ROAD: case M_ROAD2: case M_LANE: case M_POTHOLE: case M_BUMPY: case M_BUMPB: return 0xb8b8b8;
    case M_BLD: return 0x5a5048;
    case M_WATER: case M_WATER2: case M_POOL: return 0x2a5a9a;
    case M_GRASS: case M_GRASS2: case M_FIELD: case M_FIELD2: case M_PITCH: return 0x3a7a30;
    case M_SAND: case M_SAND2: return 0xc8b880;
    default: return 0x7a7268;
    }
}

static void map_marker(int cx, int cy, int r, float wx, float wz, float scale, uint32_t col, int sz, int clamp_edge)
{
    float mx = (wx - P.x) * scale, my = -(wz - P.z) * scale;
    if (clamp_edge) {
        float m = fmaxf(fabsf(mx), fabsf(my));
        if (m > r - 3) { mx = mx / m * (r - 3); my = my / m * (r - 3); }
    } else if (fabsf(mx) > r || fabsf(my) > r) return;
    gfx_rect(cx + (int)mx - sz / 2, cy + (int)my - sz / 2, sz, sz, col);
}

static void draw_radar(void)
{
    int R = 30, cx = SW - R - 5, cy = R + 5;
    float scale = 1.0f / 3.5f;   /* px per meter */
    int x, y;
    for (y = -R; y < R; y++)
        for (x = -R; x < R; x++) {
            float wx = P.x + x / scale, wz = P.z - y / scale;
            gfx_pset(cx + x, cy + y, col_scale(map_color(world_ground_mat(wx, wz)), 0.85f));
        }
    gfx_rect(cx - R - 1, cy - R - 1, 2 * R + 2, 1, 0x101010);
    gfx_rect(cx - R - 1, cy + R, 2 * R + 2, 1, 0x101010);
    gfx_rect(cx - R - 1, cy - R - 1, 1, 2 * R + 2, 0x101010);
    gfx_rect(cx + R, cy - R - 1, 1, 2 * R + 2, 0x101010);
    int i;
    int blink = ((int)(tsec * 4)) & 1;
    for (i = 0; i < NB * NB; i++) {
        float lx, lz;
        if (g_lots[i].type == L_PUMP) { world_lot_center(i, &lx, &lz); map_marker(cx, cy, R, lx, lz, scale, 0x40a0ff, 4, 0); }
        if (g_lots[i].type == L_GARAGE) { world_lot_center(i, &lx, &lz); map_marker(cx, cy, R, lx, lz, scale, 0xff9020, 4, 0); }
    }
    if (!ride.active)
        for (i = 0; i < NWAIT; i++)
            if (waiters[i].active) map_marker(cx, cy, R, waiters[i].x, waiters[i].z, scale, ptypes[waiters[i].type].marker, 3, 0);
    if (ride.active && blink) map_marker(cx, cy, R, ride.dx, ride.dz, scale, 0xff3020, 5, 1);
    /* player arrow */
    float hx = sinf(P.yaw), hz = cosf(P.yaw);
    for (i = 0; i < 6; i++) gfx_pset(cx + (int)(hx * i), cy - (int)(hz * i), 0xffffff);
    gfx_rect(cx - 1, cy - 1, 3, 3, 0xffffff);
    gfx_text_shadow(cx - 3, cy - R - 1, "N", 0xffffff);
}

static void draw_big_map(void)
{
    int S = 150, ox = (SW - S) / 2, oy = (SH - S) / 2 + 4;
    float span = SEA_X + 40;
    float sc = S / span;
    int x, y;
    gfx_rect_blend(0, 0, SW, SH, 0x000000, 140);
    for (y = 0; y < S; y++)
        for (x = 0; x < S; x++) {
            float wx = -20 + x / sc, wz = CITY + 10 - y / sc;
            gfx_pset(ox + x, oy + y, map_color(world_ground_mat(wx, wz)));
        }
#define MP(wx, wz, col, sz) gfx_rect(ox + (int)(((wx) + 20) * sc) - (sz) / 2, oy + (int)((CITY + 10 - (wz)) * sc) - (sz) / 2, sz, sz, col)
    int i;
    for (i = 0; i < NB * NB; i++) {
        float lx, lz;
        world_lot_center(i, &lx, &lz);
        int t = g_lots[i].type;
        if (t == L_PUMP) MP(lx, lz, 0x40a0ff, 5);
        else if (t == L_GARAGE) MP(lx, lz, 0xff9020, 5);
        else if (t >= L_TEMPLE && t <= L_MARKET) MP(lx, lz, 0xf0f0f0, 4);
    }
    if (!ride.active)
        for (i = 0; i < NWAIT; i++) if (waiters[i].active) MP(waiters[i].x, waiters[i].z, ptypes[waiters[i].type].marker, 3);
    for (i = 0; i < NGARL; i++) if (!garl[i].got) MP(garl[i].x, garl[i].z, 0xffb030, 2);
    if (ride.active) MP(ride.dx, ride.dz, 0xff2020, 6);
    if (((int)(tsec * 4)) & 1) MP(P.x, P.z, 0xffffff, 5);
#undef MP
    text_center(oy - 11, "RANGPUR CITY MAP", 0xffffff, 1);
    gfx_text_shadow(4, SH - 44, "  Passenger", 0x30e060);
    gfx_rect(4, SH - 43, 5, 5, 0x30e060);
    gfx_text_shadow(4, SH - 34, "  CNG Pump", 0x40a0ff);
    gfx_rect(4, SH - 33, 5, 5, 0x40a0ff);
    gfx_text_shadow(4, SH - 24, "  Garage", 0xff9020);
    gfx_rect(4, SH - 23, 5, 5, 0xff9020);
    gfx_text_shadow(4, SH - 14, "  Garland", 0xffb030);
    gfx_rect(4, SH - 13, 5, 5, 0xffb030);
    gfx_text_shadow(SW - 84, SH - 14, KP("   M: close", "BACK: close"), 0xc0c0c0);
}

static void draw_hud(void)
{
    char b[96], m[32];
    /* driver-view overlay */
    if (cam_mode == 2) {
        uint32_t b2, c2, t2;
        auto_colors(&b2, &c2, &t2);
        gfx_rect(0, 0, SW, 12, c2);
        gfx_rect(0, 12, SW, 2, col_scale(c2, 0.6f));
        gfx_rect(0, 0, 10, SH, col_scale(c2, 0.8f));
        gfx_rect(SW - 10, 0, 10, SH, col_scale(c2, 0.8f));
        gfx_line(80, SH - 30, 160, SH - 22, 0x202020);
        gfx_line(160, SH - 22, 240, SH - 30, 0x202020);
        gfx_line(80, SH - 31, 160, SH - 23, 0x303030);
        gfx_line(160, SH - 23, 240, SH - 31, 0x303030);
        gfx_rect(152, SH - 22, 16, 22, 0x252525);
        /* nimbu mirchi */
        gfx_rect(158, 14, 1, 12, 0x404040);
        gfx_rect(156, 26, 5, 5, 0xe8e030);
        gfx_rect(157, 31, 3, 7, 0x30a030);
    }
    /* top-left: money, day, clock */
    gfx_rect_blend(2, 2, 124, 30, 0x000000, 110);
    money_str(m, money);
    gfx_text_shadow(5, 5, m, money >= 0 ? 0x80ff80 : 0xff6060);
    int hh = (int)tod, mm = (int)((tod - hh) * 60);
    snprintf(b, sizeof(b), "DAY %d  %02d:%02d", day, hh, mm);
    gfx_text_shadow(5, 14, b, 0xffffff);
    gfx_text_shadow(5, 23, rank_names[rank], 0xffd060);

    draw_radar();

    if (tut_step < 3 && day == 1) {
        const char *h = tut_step == 0 ? (tut_t < 6 ? KP("Hold W / Up to drive, A D to steer", "Hold RT to drive, L-stick to steer")
                                                 : KP("Stop by the green diamond, press Enter", "Stop by the green diamond, press A"))
                      : tut_step == 1 ? "Follow the arrow to the red beam!"
                      : KP("H = horn for cows. Pay rent by 22:00!", "X = horn for cows. Pay rent by 22:00!");
        int w = gfx_text_width(h, 1) + 6;
        int hx = (SW - w) / 2;
        gfx_rect_blend(hx, 70, w, 11, 0x203060, 200);
        gfx_text_shadow(hx + 3, 72, h, 0xffffff);
    }

    /* bottom-left: speed + CNG */
    float spd = sqrtf(P.vx * P.vx + P.vz * P.vz) * 3.6f;
    gfx_rect_blend(2, SH - 26, 92, 24, 0x000000, 110);
    snprintf(b, sizeof(b), "%3d", (int)spd);
    gfx_text_big(5, SH - 24, b, 0xffffff, 2);
    gfx_text_shadow(56, SH - 23, "km/h", 0xc0c0c0);
    gfx_text_shadow(5, SH - 10, "CNG", 0xc0e0ff);
    gfx_rect(30, SH - 9, 60, 6, 0x202020);
    uint32_t fc = P.fuel > 40 ? 0x40d060 : P.fuel > 20 ? 0xf0c020 : 0xf03030;
    if (P.fuel <= 20 && (((int)(tsec * 4)) & 1)) fc = 0x802020;
    gfx_rect(30, SH - 9, (int)(P.fuel * 0.6f), 6, fc);

    /* ride panel */
    if (ride.active) {
        const PType *pt = &ptypes[ride.type];
        int px = 98, pw = SW - px - 2;
        gfx_rect_blend(px, SH - 26, pw, 24, 0x000000, 120);
        snprintf(b, sizeof(b), "%s > %s", pt->name, world_place_name(ride.lot));
        gfx_text_shadow(px + 3, SH - 24, b, pt->marker);
        int tl = (int)ride.t_left;
        if (tl < 0) tl = 0;
        snprintf(b, sizeof(b), "Rs%d +%d", (int)ride.fare, (int)ride.tipjar);
        gfx_text_shadow(px + 3, SH - 13, b, 0xffffff);
        snprintf(b, sizeof(b), "%d:%02d", tl / 60, tl % 60);
        uint32_t tc = ride.t_left > 10 ? 0xffffff : ((((int)(tsec * 4)) & 1) ? 0xff4040 : 0xffffff);
        gfx_text_shadow(px + 96, SH - 13, b, tc);
        /* mood meter */
        int mw = 40, mx0 = px + pw - mw - 4;
        gfx_text_shadow(mx0 - 10, SH - 13, ride.mood > 60 ? ":)" : ride.mood > 30 ? ":|" : ":(", 0xffffff);
        gfx_rect(mx0 + 8, SH - 12, mw - 8, 6, 0x202020);
        uint32_t mc = ride.mood > 60 ? 0x40e040 : ride.mood > 30 ? 0xf0d020 : 0xf03030;
        gfx_rect(mx0 + 8, SH - 12, (int)((mw - 8) * ride.mood / 100), 6, mc);
    } else {
        gfx_rect_blend(98, SH - 14, 150, 12, 0x000000, 90);
        gfx_text_shadow(101, SH - 12, "Find a passenger (diamond)", 0xc0ffc0);
    }

    /* action prompt */
    const char *act = 0;
    switch (action_kind) {
    case 1: act = "Pick up passenger"; break;
    case 2: act = "Drop off & collect fare"; break;
    case 3: snprintf(b, sizeof(b), "Fill CNG (Rs %d)", fuel_cost()); act = b; break;
    case 4: act = "Pappu's Garage (upgrades)"; break;
    }
    if (act) {
        int w = gfx_text_width(act, 1) + 16;
        int x = (SW - w) / 2, y = SH - 44;
        gfx_rect_blend(x - 2, y - 3, w + 4, 14, 0x000000, 150);
        button_icon(x + 5, y + 4, 'A');
        gfx_text_shadow(x + 13, y, act, 0xffffff);
    } else if (ride.active) {
        float dx = ride.dx - P.x, dz = ride.dz - P.z;
        snprintf(b, sizeof(b), "%dm", (int)sqrtf(dx * dx + dz * dz));
        text_center(SH - 40, b, 0xffd0a0, 1);
    }

    /* speech bubble (wraps to two lines) */
    if (speech_t > 0) {
        char l1[64], l2[64];
        int len = (int)strlen(speech);
        l2[0] = 0;
        snprintf(l1, sizeof(l1), "%s", speech);
        if (len > 36) {
            int cut = len / 2, k;
            for (k = 0; k < len / 2; k++) {
                if (speech[len / 2 + k] == ' ') { cut = len / 2 + k; break; }
                if (speech[len / 2 - k] == ' ') { cut = len / 2 - k; break; }
            }
            memcpy(l1, speech, cut);
            l1[cut] = 0;
            snprintf(l2, sizeof(l2), "%s", speech + cut + 1);
        }
        int w1 = gfx_text_width(l1, 1), w2 = gfx_text_width(l2, 1);
        int w = (w1 > w2 ? w1 : w2) + 8;
        int h = l2[0] ? 22 : 13;
        int x = (SW - w) / 2, y = 38;
        gfx_rect_blend(x, y, w, h, 0xffffff, 220);
        gfx_rect(x + w / 2 - 3, y + h, 6, 3, 0xf0f0f0);
        gfx_text((SW - w1) / 2, y + 3, l1, 0x101010);
        if (l2[0]) gfx_text((SW - w2) / 2, y + 12, l2, 0x101010);
    }

    /* popups */
    int i, py = banner_t > 0 ? 84 : 62;
    for (i = 0; i < NPOP; i++) {
        Popup *p = &pops[i];
        if (p->t <= 0) continue;
        int rise = (int)((2.2f - p->t) * 6);
        if (p->big) text_center(py - rise, p->txt, p->col, 1);
        else text_center(py - rise, p->txt, p->col, 1);
        py += 11;
    }
    if (banner_t > 0) {
        int w = gfx_text_width(banner, 2);
        int x = (SW - w) / 2;
        gfx_rect_blend(0, 56, SW, 22, 0x000000, 140);
        if (w > SW - 4) text_center(63, banner, 0xffd040, 1);
        else {
            gfx_text_big(x + 1, 60, banner, 0x000000, 2);
            gfx_text_big(x, 59, banner, 0xffd040, 2);
        }
    }
    if (combo_n > 1 && combo_t > 0) {
        snprintf(b, sizeof(b), "COMBO x%.1f", 1.0f + 0.5f * (combo_n - 1 > 4 ? 4 : combo_n - 1));
        gfx_text_shadow(SW - 80, 70, b, 0xff8040);
    }
    if (P.tipped) text_center(90, "OOPS! Getting back up...", 0xff8080, 1);
    if (P.two_t > 0.3f) text_center(100, "!! TWO WHEELS !!", ((int)(tsec * 8)) & 1 ? 0xffff40 : 0xff6020, 1);

    if (show_map) draw_big_map();
}

static void draw_rain(void)
{
    if (rain < 0.05f) return;
    int n = (int)(rain * 160), i;
    for (i = 0; i < n; i++) {
        uint32_t h = rng_next(&grng);
        int x = h % SW, y = (h >> 9) % SH;
        gfx_line(x, y, x - 2, y + 6, 0xa8b8c8);
    }
    gfx_rect_blend(0, 0, SW, SH, 0x506070, (int)(rain * 40));
}

/* ============================================================ menus */

static void draw_panel(int x, int y, int w, int h)
{
    gfx_rect_blend(x, y, w, h, 0x101018, 200);
    gfx_rect(x, y, w, 1, 0xffb030);
    gfx_rect(x, y + h - 1, w, 1, 0xffb030);
    gfx_rect(x, y, 1, h, 0xffb030);
    gfx_rect(x + w - 1, y, 1, h, 0xffb030);
}

static int menu_nav(int n)
{
    static float rep;
    int moved = 0;
    int up = cur.up || cur.ly > 0.5f, down = cur.down || cur.ly < -0.5f;
    int pup = prev.up || prev.ly > 0.5f, pdown = prev.down || prev.ly < -0.5f;
    if ((up && !pup) || (down && !pdown)) rep = 0.35f;
    if (up && (!pup || rep <= 0)) { menu_sel = (menu_sel + n - 1) % n; moved = 1; }
    if (down && (!pdown || rep <= 0)) { menu_sel = (menu_sel + 1) % n; moved = 1; }
    if (rep <= 0 && (up || down)) rep = 0.15f;
    rep -= 1.0f / 60;
    if (moved) audio_sfx(SFX_MENU, 0.4f);
    return PRESSED(a);
}

static void draw_title(void)
{
    gfx_rect_blend(0, 18, SW, 52, 0x000000, 120);
    /* tricolour stripe */
    gfx_rect(0, 18, SW, 2, 0xff9933);
    gfx_rect(0, 68, SW, 2, 0x138808);
    const char *t1 = "AUTO RICKSHAW";
    const char *t2 = "RAJA";
    text_center(22, t1, 0xffd040, 2);
    text_center(40, t2, 0xff9933, 3);
    text_center(74, "~ The Streets of Rangpur ~", 0xffffff, 1);
    static const char *items[] = { "Start Driving", "How to Play" };
    int i;
    for (i = 0; i < 2; i++) {
        uint32_t c = i == menu_sel ? 0xffff60 : 0xc0c0c0;
        char b[40];
        snprintf(b, sizeof(b), i == menu_sel ? "> %s <" : "%s", items[i]);
        text_center(112 + i * 13, b, c, 1);
    }
    if (((int)(tsec * 2)) & 1) text_center(150, KP("Press Enter", "Press A"), 0xffffff, 1);
    gfx_text_shadow(4, SH - 10, "Free60 libxenon homebrew", 0x909090);
}

static void draw_help(void)
{
    draw_panel(10, 6, SW - 20, SH - 12);
    text_center(10, "HOW TO PLAY", 0xffd040, 1);
    static const char *klines[] = {
        "W/Up go     S/Down brake/reverse",
        "A D steer   Space handbrake drift",
        "Enter pick up/drop/refuel/garage",
        "H horn (scares cows)  C camera",
        "JLIK look  M map  Q/R radio",
    };
    static const char *lines[] = {
        "RT go       LT brake / reverse",
        "L-stick steer  B handbrake drift",
        "A  pick up/drop/refuel/garage",
        "X horn (scares cows)  Y camera",
        "R-stick look  BACK map  LB/RB radio",
        "",
        "Pick up passengers (diamonds) and",
        "drive them to the red beam. Be",
        "quick for tips. Near misses, drifts",
        "and airtime fill the tip jar, but",
        "Aunty-ji hates stunts! Avoid cows.",
        "Pay the rent nightly. Upgrade at",
        "Pappu's Garage. Watch your CNG!",
    };
    int i;
    for (i = 0; i < (int)(sizeof(lines) / sizeof(lines[0])); i++)
        gfx_text(18, 22 + i * 10, (g_kbd_prompts && i < 5) ? klines[i] : lines[i], i < 5 ? 0xc0e0ff : 0xffffff);
    text_center(SH - 18, KP("Press Enter to go back", "Press B to go back"), 0xffff60, 1);
}

typedef struct { const char *name; int *lvl; int max; int cost[3]; const char *desc; } Upg;

static int upg_count(void) { return 5 + NPAINTS; }

static void shop_item(int i, char *out, int *cost, int *ok)
{
    static int dummy;
    Upg u[5] = {
        { "Engine tuning", &up_engine, 3, { 500, 1200, 2500 }, "Faster top speed" },
        { "Grippy tyres", &up_handling, 2, { 400, 900, 0 }, "Better steering & grip" },
        { "Horn", &up_horn, 2, { 150, 600, 0 }, "Pressure horn > Musical horn" },
        { "Big CNG tank", &up_tank, 2, { 300, 700, 0 }, "Uses less gas" },
        { "Soft shocks", &up_shocks, 2, { 350, 800, 0 }, "Potholes upset less" },
    };
    (void)dummy;
    if (i < 5) {
        int l = *u[i].lvl;
        if (l >= u[i].max) { sprintf(out, "%-16s MAX", u[i].name); *cost = 0; *ok = 0; }
        else { sprintf(out, "%-16s Lv%d>%d Rs %d", u[i].name, l, l + 1, u[i].cost[l]); *cost = u[i].cost[l]; *ok = 1; }
    } else {
        int p = i - 5;
        if (paints_owned & (1 << p)) { sprintf(out, "Paint: %-18s %s", paints[p].name, p == paint ? "[ON]" : "owned"); *cost = 0; *ok = 2; }
        else { sprintf(out, "Paint: %-18s Rs %d", paints[p].name, paints[p].cost); *cost = paints[p].cost; *ok = 1; }
    }
}

static void update_shop(void)
{
    int n = upg_count();
    if (menu_nav(n)) {
        char b[64];
        int cost, ok;
        shop_item(menu_sel, b, &cost, &ok);
        if (ok == 2) { paint = menu_sel - 5; audio_sfx(SFX_MENU, 0.6f); }
        else if (ok == 1) {
            if (money >= cost) {
                earn(-cost);
                audio_sfx(SFX_CASH, 0.8f);
                switch (menu_sel) {
                case 0: up_engine++; break;
                case 1: up_handling++; break;
                case 2: up_horn++; break;
                case 3: up_tank++; break;
                case 4: up_shocks++; break;
                default: paints_owned |= 1 << (menu_sel - 5); paint = menu_sel - 5; break;
                }
            } else audio_sfx(SFX_FAIL, 0.6f);
        }
    }
    if (PRESSED(b) || PRESSED(start)) { state = ST_PLAY; audio_sfx(SFX_MENU, 0.5f); }
}

static void draw_shop(void)
{
    draw_panel(14, 8, SW - 28, SH - 16);
    text_center(12, "PAPPU AUTO WORKS", 0xffd040, 1);
    char m[32];
    money_str(m, money);
    text_center(22, m, 0x80ff80, 1);
    int i, n = upg_count();
    for (i = 0; i < n; i++) {
        char b[64];
        int cost, ok;
        shop_item(i, b, &cost, &ok);
        uint32_t c = i == menu_sel ? 0xffff60 : (ok == 1 && money < cost) ? 0x808080 : 0xe0e0e0;
        if (i == menu_sel) gfx_rect_blend(18, 34 + i * 11, SW - 36, 10, 0xffb030, 60);
        gfx_text(22, 35 + i * 11, b, c);
    }
    text_center(SH - 18, KP("Enter: buy/apply   Space: back to road", "A: buy/apply   B: back to the road"), 0xc0c0c0, 1);
}

static void update_dayend(void)
{
    if (PRESSED(a)) {
        int rent = rent_due();
        if (money >= rent) {
            earn(-rent);
            show_banner("Rent paid. Seth-ji is happy!");
        } else {
            money -= rent;
            strikes++;
            if (strikes >= 2) { state = ST_GAMEOVER; audio_sfx(SFX_FAIL, 1); return; }
            show_banner("Rent short! Strike 1 of 2!");
            audio_sfx(SFX_FAIL, 0.8f);
        }
        day++;
        tod = DAY_START;
        rides_today = best_fare_today = cows_today = 0;
        money_day_start = money;
        P.fuel = fmaxf(P.fuel, 60);
        state = ST_PLAY;
    }
}

static void draw_dayend(void)
{
    char b[64], m[32];
    draw_panel(30, 14, SW - 60, SH - 28);
    snprintf(b, sizeof(b), "END OF DAY %d", day);
    text_center(20, b, 0xffd040, 2);
    money_str(m, money - money_day_start);
    snprintf(b, sizeof(b), "Earned today:   %s", m);
    gfx_text(44, 46, b, 0x80ff80);
    snprintf(b, sizeof(b), "Rides:          %d", rides_today);
    gfx_text(44, 57, b, 0xffffff);
    snprintf(b, sizeof(b), "Best fare:      Rs %d", best_fare_today);
    gfx_text(44, 68, b, 0xffffff);
    snprintf(b, sizeof(b), "Cows bumped:    %d", cows_today);
    gfx_text(44, 79, b, cows_today ? 0xffa0a0 : 0xffffff);
    money_str(m, money);
    snprintf(b, sizeof(b), "Wallet:         %s", m);
    gfx_text(44, 94, b, 0xffffff);
    money_str(m, rent_due());
    snprintf(b, sizeof(b), "Auto rent due:  %s", m);
    gfx_text(44, 105, b, money >= rent_due() ? 0xffff80 : 0xff6060);
    if (money < rent_due()) gfx_text(44, 118, strikes ? "Can't pay... last chance used!" : "Can't pay! You'll get a strike.", 0xff6060);
    text_center(SH - 30, KP("Press Enter to pay & sleep", "Press A to pay & sleep"), 0xffff60, 1);
}

static void draw_gameover(void)
{
    char b[64], m[32];
    draw_panel(30, 24, SW - 60, SH - 48);
    text_center(32, "GAME OVER", 0xff5050, 2);
    text_center(54, "Seth-ji took back his auto!", 0xffffff, 1);
    snprintf(b, sizeof(b), "Days survived: %d", day);
    text_center(74, b, 0xffffff, 1);
    money_str(m, total_earned);
    snprintf(b, sizeof(b), "Total earned: %s", m);
    text_center(85, b, 0x80ff80, 1);
    snprintf(b, sizeof(b), "Rides: %d   Rank: %s", total_rides, rank_names[rank]);
    text_center(96, b, 0xffd060, 1);
    snprintf(b, sizeof(b), "Cows bumped: %d", total_cows);
    text_center(107, b, 0xffa0a0, 1);
    text_center(SH - 36, KP("Press Enter for title", "Press A for title"), 0xffff60, 1);
}

static void draw_pause(void)
{
    draw_panel(80, 40, SW - 160, 90);
    text_center(48, "PAUSED", 0xffd040, 2);
    static const char *items[] = { "Resume", "How to Play", "Quit to Title" };
    int i;
    for (i = 0; i < 3; i++) {
        char b[32];
        snprintf(b, sizeof(b), i == menu_sel ? "> %s <" : "%s", items[i]);
        text_center(76 + i * 13, b, i == menu_sel ? 0xffff60 : 0xc0c0c0, 1);
    }
}

/* ============================================================ debug (test harness) */

void game_debug(int what, float v)
{
    switch (what) {
    case 0: tod = v; break;
    case 1: money = (int)v; break;
    case 2: rain = rain_target = v; break;
    case 3: P.x = v; break;
    case 4: P.z = v; break;
    case 5: P.yaw = v; break;
    case 6: P.fuel = v; break;
    case 7: if (ride.active) { P.x = ride.dx + 4; P.z = ride.dz; P.vx = P.vz = 0; } break;
    case 8: P.vx = sinf(P.yaw) * v; P.vz = cosf(P.yaw) * v; break;
    }
}

void game_debug_info(char *out, int n)
{
    snprintf(out, n, "state=%d money=%d pos=%.1f,%.1f yaw=%.2f spd=%.1f ride=%d type=%d dest=%.0f,%.0f tleft=%.1f mood=%.0f tip=%.0f act=%d fuel=%.0f tod=%.2f rides=%d",
             state, money, P.x, P.z, P.yaw, sqrtf(P.vx * P.vx + P.vz * P.vz), ride.active, ride.type, ride.dx, ride.dz,
             ride.t_left, ride.mood, ride.tipjar, action_kind, P.fuel, tod, rides_today);
}

/* ============================================================ frame */

static int help_from_pause;

int game_frame(const Input *in, float dt)
{
    cur = *in;
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0.001f) dt = 0.001f;
    int i;
    for (i = 0; i < NPOP; i++) if (pops[i].t > 0) pops[i].t -= dt;
    if (speech_t > 0) speech_t -= dt;
    if (banner_t > 0) banner_t -= dt;

    switch (state) {
    case ST_TITLE:
        tsec += dt;
        tod = 17.6f + 0.3f * sinf(tsec * 0.05f);
        update_cars(dt);
        update_cows(dt);
        audio_engine(0, 0, 0);
        audio_horn(0, 0);
        if (menu_nav(2)) {
            audio_sfx(SFX_PICKUP, 0.7f);
            if (menu_sel == 0) { new_game(); cam_init = 0; }
            else { state = ST_HELP; help_from_pause = 0; }
        }
        break;
    case ST_HELP:
        tsec += dt;
        if (PRESSED(b) || PRESSED(a) || PRESSED(start)) { state = help_from_pause ? ST_PAUSE : ST_TITLE; menu_sel = 0; }
        break;
    case ST_PLAY:
        update_play(dt);
        break;
    case ST_PAUSE:
        g_rumble = 0;
        audio_engine(0, 0, 0);
        audio_horn(0, 0);
        if (PRESSED(start) || PRESSED(b)) state = ST_PLAY;
        else if (menu_nav(3)) {
            if (menu_sel == 0) state = ST_PLAY;
            else if (menu_sel == 1) { state = ST_HELP; help_from_pause = 1; }
            else { state = ST_TITLE; menu_sel = 0; memset(&ride, 0, sizeof(ride)); }
        }
        break;
    case ST_SHOP:
        audio_engine(0.05f, 0, 1);
        audio_horn(0, 0);
        update_shop();
        break;
    case ST_DAYEND:
        audio_engine(0, 0, 0);
        audio_horn(0, 0);
        update_dayend();
        break;
    case ST_GAMEOVER:
        audio_engine(0, 0, 0);
        if (PRESSED(a)) { state = ST_TITLE; menu_sel = 0; }
        break;
    }

    setup_environment();
    int title = (state == ST_TITLE || (state == ST_HELP && !help_from_pause) || state == ST_GAMEOVER);
    update_camera(dt, title);
    draw_scene(title);
    draw_rain();

    switch (state) {
    case ST_TITLE: draw_title(); break;
    case ST_HELP: draw_help(); break;
    case ST_PLAY: draw_hud(); break;
    case ST_PAUSE: draw_hud(); draw_pause(); break;
    case ST_SHOP: draw_shop(); break;
    case ST_DAYEND: draw_dayend(); break;
    case ST_GAMEOVER: draw_gameover(); break;
    }
    prev = cur;
    return 1;
}
