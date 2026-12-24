/* AUTO RICKSHAW RAJA - platform independent game interface */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#define SW 320   /* internal render width  */
#define SH 180   /* internal render height */

typedef struct {
    float lx, ly;          /* left stick  -1..1 (y up = +1) */
    float rx, ry;          /* right stick -1..1 */
    float lt, rt;          /* triggers 0..1 */
    int a, b, x, y;
    int lb, rb, start, back;
    int up, down, left, right;
} Input;

/* framebuffer: SW*SH pixels, 0x00RRGGBB */
extern uint32_t g_fb[SW * SH];

void game_init(uint32_t seed);
/* returns 0 when the player asked to quit (title screen "Exit") */
int  game_frame(const Input *in, float dt);

/* controller rumble request 0..1 (platform applies it) */
extern float g_rumble;

/* 1 = show keyboard keys in on-screen hints (browser build sets this when
 * the player uses the keyboard), 0 = controller buttons */
extern int g_kbd_prompts;

/* audio: interleaved stereo int16 in host byte order, 48 kHz */
#define AUDIO_RATE 48000
void audio_render(int16_t *out, int frames);

#endif
