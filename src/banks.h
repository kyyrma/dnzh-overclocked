#ifndef BANKS_H
#define BANKS_H

#include <stdbool.h>

/* Sizes of the native buffers in code0/audio.c, used as limits when decoding the ROM */
enum
{
    SFX_BANK_SIZE = 131072,
    SFX_PBANK_SIZE = 262144,
    MUSIC_PBANK_SIZE = 32768,
    MUSIC_BUFFER_SIZE = 16384,
    AMBIENT_PBANK_SIZE = 16384,
    AMBIENT_BUFFER_SIZE = 10000
};

bool banks_load(void);
bool banks_has_effect(int id);
bool banks_effect_loops(int id);

#endif
