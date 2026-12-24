/* Browser (Emscripten / WebAssembly) platform layer for AUTO RICKSHAW RAJA:
 * canvas output, keyboard + gamepad input, Web Audio sound. */
#include <stdint.h>
#include <string.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include "../src/game.h"

/* ---------------------------------------------------------------- video */

static uint32_t rgba[SW * SH];

EM_JS(void, js_blit, (const uint32_t *px, int w, int h), {
    var c = Module.canvas;
    if (!c) return;
    if (!Module.ctx2d) {
        c.width = w;
        c.height = h;
        Module.ctx2d = c.getContext('2d');
        Module.img = Module.ctx2d.createImageData(w, h);
    }
    Module.img.data.set(HEAPU8.subarray(px, px + w * h * 4));
    Module.ctx2d.putImageData(Module.img, 0, 0);
});

static void present(void)
{
    int i;
    /* 0x00RRGGBB -> bytes R,G,B,A (little-endian 0xAABBGGRR) */
    for (i = 0; i < SW * SH; i++) {
        uint32_t c = g_fb[i];
        rgba[i] = 0xff000000u | ((c & 0xff) << 16) | (c & 0xff00) | ((c >> 16) & 0xff);
    }
    js_blit(rgba, SW, SH);
}

/* ---------------------------------------------------------------- audio */

#define MAX_AUDIO 4096
static int16_t abuf[MAX_AUDIO * 2];
static float aout[MAX_AUDIO * 2];

/* called from the Web Audio callback: render n stereo frames as floats */
EMSCRIPTEN_KEEPALIVE float *web_audio(int n)
{
    int i;
    if (n > MAX_AUDIO) n = MAX_AUDIO;
    audio_render(abuf, n);
    for (i = 0; i < n * 2; i++) aout[i] = abuf[i] * (1.0f / 32768.0f);
    return aout;
}

/* ---------------------------------------------------------------- input */

enum {
    K_UP, K_DOWN, K_LEFT, K_RIGHT, K_W, K_S, K_A, K_D,
    K_SPACE, K_ENTER, K_H, K_C, K_M, K_Q, K_E, K_ESC, K_P, K_BACKSPACE,
    K_I, K_J, K_K, K_L, K_R, K_COUNT
};
static int key_down[K_COUNT];
static int tapped[K_COUNT];   /* went down since the last frame (catches very short taps) */

static int key_index(const char *code)
{
    static const char *names[K_COUNT] = {
        "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "KeyW", "KeyS", "KeyA", "KeyD",
        "Space", "Enter", "KeyH", "KeyC", "KeyM", "KeyQ", "KeyE", "Escape", "KeyP", "Backspace",
        "KeyI", "KeyJ", "KeyK", "KeyL", "KeyR",
    };
    int i;
    for (i = 0; i < K_COUNT; i++)
        if (!strcmp(code, names[i])) return i;
    if (!strcmp(code, "NumpadEnter")) return K_ENTER;
    if (!strcmp(code, "Tab")) return K_M;
    return -1;
}

static EM_BOOL on_key(int type, const EmscriptenKeyboardEvent *e, void *user)
{
    (void)user;
    int k = key_index(e->code);
    if (k < 0) return EM_FALSE;          /* let the browser handle other keys */
    key_down[k] = (type == EMSCRIPTEN_EVENT_KEYDOWN);
    if (key_down[k]) { tapped[k] = 1; g_kbd_prompts = 1; }
    return EM_TRUE;                      /* stop arrows/space from scrolling the page */
}

static EM_BOOL on_blur(int type, const EmscriptenFocusEvent *e, void *user)
{
    (void)type; (void)e; (void)user;
    memset(key_down, 0, sizeof(key_down));   /* no stuck keys after alt-tab */
    return EM_FALSE;
}

static float dz(double v)
{
    float f = (float)v;
    const float d = 0.2f;
    if (f > -d && f < d) return 0;
    f = f > 0 ? (f - d) / (1 - d) : (f + d) / (1 - d);
    return f > 1 ? 1 : f < -1 ? -1 : f;
}

static void read_input(Input *in)
{
    memset(in, 0, sizeof(*in));
    /* keyboard: a key counts as held this frame if it is down or was tapped */
    int keys[K_COUNT], i0;
    for (i0 = 0; i0 < K_COUNT; i0++) {
        keys[i0] = key_down[i0] || tapped[i0];
        tapped[i0] = 0;
    }
    int up = keys[K_UP] || keys[K_W], down = keys[K_DOWN] || keys[K_S];
    int left = keys[K_LEFT] || keys[K_A], right = keys[K_RIGHT] || keys[K_D];
    in->rt = up ? 1.0f : 0.0f;
    in->lt = down ? 1.0f : 0.0f;
    in->lx = (float)(right - left);
    in->up = up; in->down = down; in->left = left; in->right = right;
    in->a = keys[K_ENTER] || keys[K_E];
    in->b = keys[K_SPACE] || keys[K_BACKSPACE];
    in->x = keys[K_H];
    in->y = keys[K_C];
    in->back = keys[K_M];
    in->lb = keys[K_Q];
    in->rb = keys[K_R];
    in->start = keys[K_ESC] || keys[K_P];
    in->rx = (float)(keys[K_L] - keys[K_J]);
    in->ry = (float)(keys[K_I] - keys[K_K]);

    /* first connected gamepad (standard mapping), merged with the keyboard */
    if (emscripten_sample_gamepad_data() == EMSCRIPTEN_RESULT_SUCCESS) {
        int n = emscripten_get_num_gamepads(), i;
        for (i = 0; i < n; i++) {
            EmscriptenGamepadEvent g;
            if (emscripten_get_gamepad_status(i, &g) != EMSCRIPTEN_RESULT_SUCCESS || !g.connected) continue;
#define BTN(k) (g.numButtons > (k) && (g.digitalButton[k] || g.analogButton[k] > 0.5))
#define TRG(k) (g.numButtons > (k) ? (float)g.analogButton[k] : 0.0f)
            if (g.numAxes >= 2) {
                float lx = dz(g.axis[0]), ly = -dz(g.axis[1]);
                if (lx != 0) in->lx = lx;
                if (ly != 0) in->ly = ly;
            }
            if (g.numAxes >= 4) {
                float rx = dz(g.axis[2]), ry = -dz(g.axis[3]);
                if (rx != 0) in->rx = rx;
                if (ry != 0) in->ry = ry;
            }
            if (TRG(7) > in->rt) in->rt = TRG(7);
            if (TRG(6) > in->lt) in->lt = TRG(6);
            in->a |= BTN(0); in->b |= BTN(1); in->x |= BTN(2); in->y |= BTN(3);
            in->lb |= BTN(4); in->rb |= BTN(5);
            in->back |= BTN(8); in->start |= BTN(9);
            in->up |= BTN(12); in->down |= BTN(13); in->left |= BTN(14); in->right |= BTN(15);
            {   /* any gamepad activity switches the hints to controller buttons */
                int k, act = 0;
                for (k = 0; k < g.numButtons && k < 17; k++) act |= BTN(k);
                for (k = 0; k < g.numAxes && k < 4; k++) act |= dz(g.axis[k]) != 0;
                if (act) g_kbd_prompts = 0;
            }
#undef BTN
#undef TRG
            break;
        }
    }
}

/* read-only status line for automated browser tests (Module._web_info()) */
void game_debug_info(char *out, int n);
EMSCRIPTEN_KEEPALIVE const char *web_info(void)
{
    static char buf[512];
    game_debug_info(buf, sizeof(buf));
    return buf;
}

/* ---------------------------------------------------------------- main loop */

static double last_ms;

static void frame(void)
{
    double now = emscripten_get_now();
    float dt = (float)((now - last_ms) / 1000.0);
    last_ms = now;
    Input in;
    read_input(&in);
    game_frame(&in, dt);
    present();
}

int main(void)
{
    g_kbd_prompts = 1;
    game_init((uint32_t)emscripten_get_now() | 1);
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 1, on_key);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 1, on_key);
    emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 1, on_blur);
    last_ms = emscripten_get_now();
    emscripten_set_main_loop(frame, 0, 0);
    return 0;
}
