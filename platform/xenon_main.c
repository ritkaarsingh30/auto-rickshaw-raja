/* Xbox 360 (libxenon / XeLL) platform layer for AUTO RICKSHAW RAJA */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <xenos/xenos.h>
#include <console/console.h>
#include <input/input.h>
#include <usb/usbmain.h>
#include <xenon_soc/xenon_power.h>
#include <xenon_sound/sound.h>
#include <ppc/timebase.h>
#include <ppc/cache.h>
#include <time/time.h>
#include "../src/game.h"

struct ati_info {
    uint32_t unknown1[4];
    uint32_t base;
    uint32_t unknown2[8];
    uint32_t width;
    uint32_t height;
} __attribute__ ((__packed__));

static uint32_t *fb;
static int fb_w, fb_h, fb_pitch_w;      /* pitch rounded to 32 px tiles */
static int dst_x, dst_y, dst_w, dst_h;

#define MAXW 1920
static int colpart[MAXW];
static uint16_t src_x[MAXW];

static void video_setup(void)
{
    struct ati_info *ai = (struct ati_info *)0xec806100ULL;
    fb = (uint32_t *)(long)(ai->base | 0x80000000);
    fb_w = ai->width;
    fb_h = ai->height;
    fb_pitch_w = ((fb_w + 31) >> 5) << 5;

    int ox = 0, oy = 0;
    if (xenos_is_overscan()) { ox = fb_w / 28; oy = fb_h / 28; }
    int aw = fb_w - 2 * ox, ah = fb_h - 2 * oy;
    /* largest 16:9 area, integer scale when possible */
    int sx = aw / SW, sy = ah / SH;
    int s = sx < sy ? sx : sy;
    if (s >= 1) { dst_w = SW * s; dst_h = SH * s; }
    else { dst_w = aw; dst_h = aw * SH / SW; }
    if (dst_w > aw) dst_w = aw;
    if (dst_h > ah) dst_h = ah;
    dst_x = ox + (aw - dst_w) / 2;
    dst_y = oy + (ah - dst_h) / 2;

    int x;
    for (x = 0; x < fb_w && x < MAXW; x++)
        colpart[x] = ((x >> 5) << 10) + (x & 3) + (((x & 31) >> 2) << 3);
    for (x = 0; x < dst_w && x < MAXW; x++)
        src_x[x] = (uint16_t)(x * SW / dst_w);

    /* clear whole screen to black (letterbox borders) */
    memset(fb, 0, fb_pitch_w * (((fb_h + 31) >> 5) << 5) * 4);
    memdcbst(fb, fb_pitch_w * (((fb_h + 31) >> 5) << 5) * 4);
}

static inline uint32_t to_fb(uint32_t c)
{
    /* 0x00RRGGBB -> Xenos BGRA big-endian layout (b<<24 | g<<16 | r<<8) */
    return __builtin_bswap32(c);
}

static void present(void)
{
    int y, x;
    static uint32_t rowbuf[SW];
    int last_sy = -1;
    for (y = 0; y < dst_h; y++) {
        int sy = y * SH / dst_h;
        if (sy != last_sy) {
            const uint32_t *src = g_fb + sy * SW;
            for (x = 0; x < SW; x++) rowbuf[x] = to_fb(src[x]);
            last_sy = sy;
        }
        int fy = y + dst_y;
        int rowbase = (fy >> 5) * 32 * fb_pitch_w + (((fy & 31) >> 1) << 6) + ((fy & 1) << 2);
        int xr = (fy & 8) << 2;
        int fx = dst_x;
        for (x = 0; x < dst_w; x++, fx++)
            fb[(rowbase + colpart[fx]) ^ xr] = rowbuf[src_x[x]];
    }
    memdcbst(fb, fb_pitch_w * (((fb_h + 31) >> 5) << 5) * 4);
}

/* ---------------------------------------------------------------- audio */

#define CHUNK_FRAMES 512                    /* 2048 bytes = one hw descriptor */
static int16_t abuf[CHUNK_FRAMES * 2];

static void pump_audio(void)
{
    int guard = 0;
    while (xenon_sound_get_unplayed() < CHUNK_FRAMES * 4 * 6 && guard++ < 12) {
        int i;
        audio_render(abuf, CHUNK_FRAMES);
        for (i = 0; i < CHUNK_FRAMES * 2; i++) abuf[i] = (int16_t)__builtin_bswap16((uint16_t)abuf[i]);
        xenon_sound_submit(abuf, sizeof(abuf));
    }
}

/* ---------------------------------------------------------------- input */

static float stick(int v)
{
    float f = v / 32767.0f;
    const float dz = 0.22f;
    if (f > -dz && f < dz) return 0;
    if (f > 0) f = (f - dz) / (1 - dz); else f = (f + dz) / (1 - dz);
    if (f > 1) f = 1;
    if (f < -1) f = -1;
    return f;
}

static void read_input(Input *in)
{
    struct controller_data_s c;
    memset(in, 0, sizeof(*in));
    memset(&c, 0, sizeof(c));
    int p;
    /* get_controller_data() returns 1 only when a fresh USB report arrived,
     * but always copies the latest state, so use it unconditionally.
     * Accept input from any of the 4 ports (first one with activity). */
    for (p = 0; p < 4; p++) {
        struct controller_data_s t;
        memset(&t, 0, sizeof(t));
        get_controller_data(&t, p);
        if (t.a || t.b || t.x || t.y || t.start || t.back || t.lt || t.rt || t.lb || t.rb ||
            t.up || t.down || t.left || t.right || t.logo ||
            t.s1_x > 9000 || t.s1_x < -9000 || t.s1_y > 9000 || t.s1_y < -9000 ||
            t.s2_x > 9000 || t.s2_x < -9000 || t.s2_y > 9000 || t.s2_y < -9000) { c = t; break; }
        if (p == 0) c = t;
    }
    in->lx = stick(c.s1_x);
    in->ly = stick(c.s1_y);
    in->rx = stick(c.s2_x);
    in->ry = stick(c.s2_y);
    in->lt = c.lt / 255.0f;
    in->rt = c.rt / 255.0f;
    in->a = c.a; in->b = c.b; in->x = c.x; in->y = c.y;
    in->lb = c.lb; in->rb = c.rb;
    in->start = c.start; in->back = c.back;
    in->up = c.up; in->down = c.down; in->left = c.left; in->right = c.right;
}

static int state_rumble_changed(int last, int now)
{
    if (last < 0) return 1;
    if (now == 0) return last != 0;
    return now - last > 24 || last - now > 24;
}

int main(void)
{
    xenos_init(VIDEO_MODE_AUTO);
    console_init();
    printf("AUTO RICKSHAW RAJA - loading Rangpur...\n");
    xenon_make_it_faster(XENON_SPEED_FULL);
    usb_init();
    usb_do_poll();
    xenon_sound_init();

    uint64_t seed_tb = mftb();
    game_init((uint32_t)(seed_tb ^ (seed_tb >> 32)) | 1);

    console_close();     /* stop console printing over our framebuffer */
    video_setup();

    uint64_t last = mftb();
    const uint64_t tb_per_frame = PPC_TIMEBASE_FREQ / 60;
    for (;;) {
        Input in;
        usb_do_poll();
        read_input(&in);

        uint64_t now = mftb();
        float dt = (float)(now - last) / (float)PPC_TIMEBASE_FREQ;
        last = now;

        game_frame(&in, dt);
        {
            static int last_r = -1;
            int r = (int)(g_rumble * 255.0f);
            if (state_rumble_changed(last_r, r)) {
                set_controller_rumble(0, (uint8_t)r, (uint8_t)(r * 3 / 4));
                last_r = r;
            }
        }
        present();
        pump_audio();

        /* cap at 60 fps; keep feeding audio while waiting */
        while (mftb() - now < tb_per_frame) {
            pump_audio();
            udelay(500);
        }
    }
    return 0;
}
