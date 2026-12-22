/* Headless PC test harness: runs the game with scripted input,
 * dumps PPM screenshots and a WAV of the audio. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/game.h"
void game_debug(int what, float v);
void game_debug_info(char *out, int n);

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SW, SH);
    for (int i = 0; i < SW * SH; i++) {
        unsigned char rgb[3] = { (g_fb[i] >> 16) & 255, (g_fb[i] >> 8) & 255, g_fb[i] & 255 };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/* script line: <frame_from> <frame_to> <field>=<value> ...  | shot <frame> name */
typedef struct { int f0, f1; char key[8]; float val; } Ev;
static Ev evs[8192];
static int nev;
typedef struct { int frame; char name[64]; } Shot;
static Shot shots[256];
static int nshots;

static void apply(Input *in, const char *k, float v)
{
    if (!strcmp(k, "lx")) in->lx = v; else if (!strcmp(k, "ly")) in->ly = v;
    else if (!strcmp(k, "rx")) in->rx = v; else if (!strcmp(k, "ry")) in->ry = v;
    else if (!strcmp(k, "lt")) in->lt = v; else if (!strcmp(k, "rt")) in->rt = v;
    else if (!strcmp(k, "a")) in->a = (int)v; else if (!strcmp(k, "b")) in->b = (int)v;
    else if (!strcmp(k, "x")) in->x = (int)v; else if (!strcmp(k, "y")) in->y = (int)v;
    else if (!strcmp(k, "lb")) in->lb = (int)v; else if (!strcmp(k, "rb")) in->rb = (int)v;
    else if (!strcmp(k, "start")) in->start = (int)v; else if (!strcmp(k, "back")) in->back = (int)v;
    else if (!strcmp(k, "up")) in->up = (int)v; else if (!strcmp(k, "down")) in->down = (int)v;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s script outdir [frames]\n", argv[0]); return 1; }
    FILE *s = fopen(argv[1], "r");
    char line[256];
    int total = argc > 3 ? atoi(argv[3]) : 0;
    while (s && fgets(line, sizeof line, s)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        if (!strncmp(line, "dbg", 3)) {
            Ev *e = &evs[nev++];
            int w;
            sscanf(line + 3, "%d %d %f", &e->f0, &w, &e->val);
            e->f1 = -1 - w;   /* marker for debug event */
            continue;
        }
        if (!strncmp(line, "info", 4)) {
            Ev *e = &evs[nev++];
            sscanf(line + 4, "%d", &e->f0);
            e->f1 = -1000;
            continue;
        }
        if (!strncmp(line, "shot", 4)) {
            sscanf(line + 4, "%d %63s", &shots[nshots].frame, shots[nshots].name);
            if (shots[nshots].frame > total) total = shots[nshots].frame;
            nshots++;
            continue;
        }
        int f0, f1, off;
        if (sscanf(line, "%d %d%n", &f0, &f1, &off) != 2) continue;
        char *p = line + off, kv[32];
        int n;
        while (sscanf(p, "%31s%n", kv, &n) == 1) {
            char *eq = strchr(kv, '=');
            if (eq) { *eq = 0; Ev *e = &evs[nev++]; e->f0 = f0; e->f1 = f1; strcpy(e->key, kv); e->val = atof(eq + 1); }
            p += n;
        }
        if (f1 > total) total = f1;
    }
    if (s) fclose(s);

    game_init(1234);
    FILE *wav = fopen("/dev/null", "wb");
    char path[512];
    snprintf(path, sizeof path, "%s/audio.raw", argv[2]);
    wav = fopen(path, "wb");
    static int16_t abuf[800 * 2];
    clock_t t0 = clock();
    for (int fr = 0; fr <= total; fr++) {
        Input in;
        memset(&in, 0, sizeof in);
        for (int i = 0; i < nev; i++) {
            if (evs[i].f1 == -1000) {
                if (evs[i].f0 == fr) { char b[512]; game_debug_info(b, sizeof b); printf("[%d] %s\n", fr, b); }
            } else if (evs[i].f1 < 0) {
                if (evs[i].f0 == fr) game_debug(-1 - evs[i].f1, evs[i].val);
            } else if (fr >= evs[i].f0 && fr <= evs[i].f1) apply(&in, evs[i].key, evs[i].val);
        }
        game_frame(&in, 1.0f / 60.0f);
        audio_render(abuf, 800);
        if (wav) fwrite(abuf, sizeof(int16_t), 1600, wav);
        for (int i = 0; i < nshots; i++)
            if (shots[i].frame == fr) {
                snprintf(path, sizeof path, "%s/%s.ppm", argv[2], shots[i].name);
                save_ppm(path);
            }
    }
    if (wav) fclose(wav);
    double el = (double)(clock() - t0) / CLOCKS_PER_SEC;
    printf("%d frames in %.2fs (%.2f ms/frame incl. audio)\n", total + 1, el, el * 1000 / (total + 1));
    return 0;
}
