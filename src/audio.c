/* Tiny synthesizer: two-stroke engine, horns, sfx, procedural filmi/bhangra radio */
#include <math.h>
#include <string.h>
#include "game.h"
#include "audio.h"

#define TAU 6.28318531f
#define NV 12

static float master = 0.8f;
static float eng_rpm, eng_thr;
static int eng_on;
static int horn_on, horn_lvl;
static float rain_amt;
static int station;

static uint32_t nseed = 22222;
static inline float noise(void)
{
    nseed = nseed * 1664525u + 1013904223u;
    return ((int)(nseed >> 9) - (1 << 22)) * (1.0f / (1 << 22));
}

typedef struct { int id; float t, vol, a, b; } Voice;
static Voice voices[NV];

void audio_engine(float rpm01, float throttle, int running)
{
    eng_rpm = rpm01; eng_thr = throttle; eng_on = running;
}
void audio_horn(int on, int level) { horn_on = on; horn_lvl = level; }
void audio_music(int s) { station = s; }
void audio_rain(float a) { rain_amt = a; }
void audio_master(float v) { master = v; }

void audio_sfx(int id, float vol)
{
    int i, best = 0;
    float bt = -1;
    for (i = 0; i < NV; i++) {
        if (voices[i].id < 0) { best = i; bt = 1e9f; break; }
        if (voices[i].t > bt) { bt = voices[i].t; best = i; }
    }
    voices[best].id = id;
    voices[best].t = 0;
    voices[best].vol = vol;
    voices[best].a = 0;
    voices[best].b = 300.0f + (nseed % 300);
    nseed = nseed * 1664525u + 1013904223u;
}

static float sq(float ph) { return (ph - floorf(ph)) < 0.5f ? 1.0f : -1.0f; }
static float saw(float ph) { return 2.0f * (ph - floorf(ph)) - 1.0f; }

static float voice_sample(Voice *v, float dt)
{
    float t = v->t, s = 0;
    v->t += dt;
    switch (v->id) {
    case SFX_CRASH:
        if (t > 0.6f) { v->id = -1; return 0; }
        v->a = v->a * 0.8f + noise() * 0.2f;
        s = v->a * 2.2f * expf(-t * 7) + sinf(TAU * 55 * t) * expf(-t * 10) * 0.8f;
        break;
    case SFX_BUMP:
        if (t > 0.25f) { v->id = -1; return 0; }
        s = sinf(TAU * (90 - t * 120) * t) * expf(-t * 18) + noise() * 0.2f * expf(-t * 30);
        break;
    case SFX_MOO: {
        if (t > 1.3f) { v->id = -1; return 0; }
        float f = 120 - t * 25 + sinf(t * 30) * 2;
        float env = (t < 0.15f ? t / 0.15f : 1.0f) * (t > 0.9f ? (1.3f - t) / 0.4f : 1.0f);
        v->b += f * dt;
        float raw = saw(v->b);
        v->a += (raw - v->a) * 0.08f;   /* muffled */
        s = v->a * env * 1.6f;
        break;
    }
    case SFX_CASH:
        if (t > 0.7f) { v->id = -1; return 0; }
        s = sinf(TAU * 1318 * t) * expf(-t * 8) * 0.5f;
        if (t > 0.08f) s += sinf(TAU * 1760 * (t - 0.08f)) * expf(-(t - 0.08f) * 6) * 0.6f;
        if (t < 0.05f) s += noise() * 0.3f;
        break;
    case SFX_PICKUP: case SFX_FANFARE: case SFX_FAIL: case SFX_MENU: case SFX_GARLAND: {
        static const float up[] = { 523, 659, 784, 1047, 0 };
        static const float fan[] = { 392, 494, 587, 784, 698, 784, 988, 0 };
        static const float fail[] = { 392, 330, 262, 196, 0 };
        static const float menu[] = { 880, 0 };
        static const float gar[] = { 1568, 2093, 2637, 3136, 0 };
        const float *seq = up;
        float step = 0.09f;
        if (v->id == SFX_FANFARE) { seq = fan; step = 0.13f; }
        if (v->id == SFX_FAIL) { seq = fail; step = 0.16f; }
        if (v->id == SFX_MENU) { seq = menu; step = 0.06f; }
        if (v->id == SFX_GARLAND) { seq = gar; step = 0.05f; }
        int k = (int)(t / step);
        float lt = t - k * step;
        int n;
        for (n = 0; seq[n] > 0; n++) ;
        if (k >= n + 3) { v->id = -1; return 0; }
        if (k < n) {
            float f = seq[k];
            float env = expf(-lt * 14);
            if (v->id == SFX_FANFARE) /* shehnai-ish: nasal square + vibrato */
                s = (sq(f * lt + 0.004f * sinf(t * 35)) * 0.35f + sinf(TAU * f * lt) * 0.4f) * (expf(-lt * 4));
            else
                s = (sinf(TAU * f * lt) * 0.7f + sq(f * lt) * 0.12f) * env;
        }
        break;
    }
    case SFX_WHOOSH: {
        if (t > 0.5f) { v->id = -1; return 0; }
        float env = sinf(t / 0.5f * 3.14159f);
        v->a += (noise() - v->a) * (0.05f + t * 0.3f);
        s = v->a * env * 1.5f;
        break;
    }
    case SFX_FARHORN: {
        if (t > 0.35f) { v->id = -1; return 0; }
        v->a += (sq(v->b * t) - v->a) * 0.1f;
        s = v->a * 0.5f * (t < 0.02f ? t / 0.02f : 1.0f);
        break;
    }
    case SFX_FILL:
        if (t > 0.9f) { v->id = -1; return 0; }
        v->a += (noise() - v->a) * 0.5f;
        s = v->a * 0.4f * (t < 0.1f ? t * 10 : 1.0f) * (t > 0.7f ? (0.9f - t) * 5 : 1.0f);
        break;
    default:
        v->id = -1;
    }
    return s * v->vol;
}

/* ---------------------------------------------------------- engine */

static float eng_ph, eng_env, eng_lp, eng_ph2;

static float engine_sample(float dt)
{
    if (!eng_on) { eng_env *= 0.999f; return 0; }
    float f = 18 + eng_rpm * 52 + eng_thr * 6;     /* firing rate of a little two-stroke */
    eng_ph += f * dt;
    if (eng_ph >= 1.0f) { eng_ph -= 1.0f; eng_env = 1.0f; }
    eng_env *= 0.9965f - eng_rpm * 0.002f;
    eng_ph2 += (f * 2.0f) * dt;
    float raw = (sinf(TAU * eng_ph2) * 0.6f + noise() * 0.5f) * eng_env;
    eng_lp += (raw - eng_lp) * (0.12f + eng_rpm * 0.15f);
    return eng_lp * (0.32f + eng_thr * 0.25f);
}

/* ------------------------------------------------------------ horn */

static float horn_ph1, horn_ph2, horn_lp, horn_env, horn_t;

static float horn_sample(float dt)
{
    float target = horn_on ? 1.0f : 0.0f;
    horn_env += (target - horn_env) * 0.004f;
    if (horn_env < 0.001f) { horn_t = 0; return 0; }
    horn_t += dt;
    float f1, f2;
    if (horn_lvl >= 2) {
        /* musical truck horn: plays a little tune while held */
        static const float tune[] = { 523, 659, 784, 659, 880, 784, 659, 523 };
        int k = ((int)(horn_t / 0.16f)) & 7;
        f1 = tune[k]; f2 = f1 * 1.5f;
    } else if (horn_lvl == 1) {
        f1 = 310; f2 = 392;   /* pressure horn */
    } else {
        f1 = 440; f2 = 554;   /* classic paa-paa */
    }
    horn_ph1 += f1 * dt;
    horn_ph2 += f2 * dt;
    float raw = sq(horn_ph1) * 0.5f + sq(horn_ph2) * 0.5f;
    if (horn_lvl == 1) raw = saw(horn_ph1) * 0.6f + saw(horn_ph2) * 0.6f;
    horn_lp += (raw - horn_lp) * 0.25f;
    return horn_lp * horn_env * (horn_lvl == 1 ? 0.55f : 0.42f);
}

/* ----------------------------------------------------------- music */

#define KSN 2048
typedef struct { float buf[KSN]; int len, pos; float amp; } KS;
static KS sitar, tumbi;

static void ks_pluck(KS *k, float f, float amp)
{
    int i;
    k->len = (int)(AUDIO_RATE / f);
    if (k->len > KSN - 1) k->len = KSN - 1;
    if (k->len < 4) k->len = 4;
    for (i = 0; i < k->len; i++) k->buf[i] = noise();
    k->pos = 0;
    k->amp = amp;
}

static float ks_tick(KS *k, float damp)
{
    if (!k->len) return 0;
    int n = k->pos + 1;
    if (n >= k->len) n = 0;
    float out = k->buf[k->pos];
    k->buf[k->pos] = (out + k->buf[n]) * 0.5f * damp;
    k->pos = n;
    /* sitar "jawari" buzz: soft asymmetric clip */
    float b = out + 0.35f * out * out;
    return b * k->amp;
}

static double mus_t;
static int mus_step = -1;
static float drum_lo_t = 9, drum_hi_t = 9, drum_lo_f = 90, drum_hi_f = 500, drum_amp_lo, drum_amp_hi;
static float drone_ph[3];
static uint32_t mel_seed = 777;
static int mel_note = 0;
static int phrase[32];
static int phrase_bar = -1;

static const int bhairav[] = { 0, 1, 4, 5, 7, 8, 11, 12, 13, 16, 17, 19 };

static void make_phrase(void)
{
    int i;
    for (i = 0; i < 32; i++) {
        mel_seed = mel_seed * 1103515245u + 12345u;
        int r = (mel_seed >> 16) % 9;
        if (r < 3) mel_note += 1;
        else if (r < 6) mel_note -= 1;
        else if (r == 6) mel_note += 2;
        else if (r == 7) mel_note -= 2;
        if (mel_note < 0) mel_note = 1;
        if (mel_note > 11) mel_note = 10;
        phrase[i] = ((mel_seed >> 20) % 4 == 0) ? -1 : mel_note;   /* rests */
    }
}

static float music_sample(float dt)
{
    if (!station) return 0;
    float bpm = station == 1 ? 96.0f : 126.0f;
    float step_len = 60.0f / bpm / 4.0f;
    mus_t += dt;
    int step = (int)(mus_t / step_len);
    if (step != mus_step) {
        mus_step = step;
        int s16 = step & 15;
        int bar = step >> 4;
        if (station == 1) {
            /* teentaal-ish tabla: dha dhin dhin dha | dha dhin dhin dha | dha tin tin na | na dhin dhin dha */
            static const char *bol = "DdhDDdhDDttnndhD";
            char c = bol[s16];
            if (s16 & 1) c = (c == 'D') ? 'n' : c;
            if (c == 'D' || c == 'd') { drum_lo_t = 0; drum_lo_f = 85; drum_amp_lo = c == 'D' ? 0.9f : 0.6f; }
            if (c != 'h') { drum_hi_t = 0; drum_hi_f = c == 't' ? 620 : 480; drum_amp_hi = 0.45f; }
            if ((bar >> 2) != phrase_bar) { phrase_bar = bar >> 2; make_phrase(); }
            if (!(step & 1)) {
                int n = phrase[((bar & 3) * 8 + (s16 >> 1)) & 31];
                if (n >= 0) ks_pluck(&sitar, 146.83f * powf(2.0f, bhairav[n] / 12.0f) * 2, 0.55f);
            }
        } else {
            /* bhangra dhol: chaal rhythm */
            static const char *dhol = "B.tB.tB.B.tB.tBt";
            char c = dhol[s16];
            if (c == 'B') { drum_lo_t = 0; drum_lo_f = 70; drum_amp_lo = 1.0f; }
            if (c == 't') { drum_hi_t = 0; drum_hi_f = 700; drum_amp_hi = 0.6f; }
            if ((step % 4) == 0 || (step % 16) == 6 || (step % 16) == 14) {
                static const int riff[] = { 0, 0, 7, 5, 4, 5, 7, 12 };
                int n = riff[(step / 4 + (step % 16 == 6)) & 7];
                ks_pluck(&tumbi, 587.33f * powf(2.0f, n / 12.0f), 0.4f);
            }
        }
    }
    float s = 0;
    /* drums */
    if (drum_lo_t < 1) {
        drum_lo_t += dt;
        float f = drum_lo_f * (1.0f + 0.6f * expf(-drum_lo_t * 30));
        s += sinf(TAU * f * drum_lo_t) * expf(-drum_lo_t * (station == 1 ? 7 : 9)) * drum_amp_lo;
    }
    if (drum_hi_t < 1) {
        drum_hi_t += dt;
        s += (sinf(TAU * drum_hi_f * drum_hi_t) * 0.7f + noise() * 0.3f * expf(-drum_hi_t * 80)) *
             expf(-drum_hi_t * 22) * drum_amp_hi;
    }
    if (station == 1) {
        s += ks_tick(&sitar, 0.9985f);
        /* tanpura drone Sa-Pa-Sa */
        static const float df[3] = { 73.42f, 110.0f, 146.83f };
        int i;
        float swell = 0.5f + 0.5f * sinf((float)mus_t * 1.7f);
        for (i = 0; i < 3; i++) {
            drone_ph[i] += df[i] * dt;
            if (drone_ph[i] > 1) drone_ph[i] -= 1;
            s += saw(drone_ph[i]) * 0.035f * (i == 1 ? swell : 1.0f - swell * 0.5f);
        }
    } else {
        s += ks_tick(&tumbi, 0.996f) * 1.2f;
    }
    return s * 0.45f;
}

/* -------------------------------------------------------------- mix */

static float rain_lp;

void audio_render(int16_t *out, int frames)
{
    const float dt = 1.0f / AUDIO_RATE;
    int i, k;
    static int init;
    if (!init) {
        for (k = 0; k < NV; k++) voices[k].id = -1;
        init = 1;
    }
    for (i = 0; i < frames; i++) {
        float m = 0, sfx = 0;
        for (k = 0; k < NV; k++)
            if (voices[k].id >= 0) sfx += voice_sample(&voices[k], dt);
        m += engine_sample(dt);
        m += horn_sample(dt);
        m += music_sample(dt);
        if (rain_amt > 0.01f) {
            rain_lp += (noise() - rain_lp) * 0.3f;
            m += rain_lp * rain_amt * 0.25f;
        }
        m += sfx;
        m *= master;
        /* soft clip */
        if (m > 1) m = 1;
        if (m < -1) m = -1;
        m = m * (1.5f - 0.5f * m * m);
        int16_t v = (int16_t)(m * 22000.0f);
        out[i * 2] = v;
        out[i * 2 + 1] = v;
    }
}
