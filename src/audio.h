#ifndef AUDIO_H
#define AUDIO_H

enum {
    SFX_CRASH, SFX_MOO, SFX_CASH, SFX_PICKUP, SFX_WHOOSH, SFX_BUMP,
    SFX_FARHORN, SFX_MENU, SFX_FILL, SFX_FANFARE, SFX_FAIL, SFX_GARLAND,
};

void audio_engine(float rpm01, float throttle, int running);
void audio_horn(int on, int level);
void audio_sfx(int id, float vol);
void audio_music(int station);     /* 0 off, 1 filmi, 2 bhangra */
void audio_rain(float amount);
void audio_master(float vol);

#endif
