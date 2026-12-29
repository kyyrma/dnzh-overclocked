#include <SDL.h>
#include "gamedefs.h"
#include "audio_api.h"
#include "audio_sdl.h"

static SDL_AudioDeviceID dev;
static void (*render)(int16_t *stereo, int frames);

static void SDLCALL pull(void *userdata, Uint8 *stream, int bytes) {
    (void)userdata;
    render((int16_t *)stream, bytes / (SOUND_CHANNELS * sizeof(int16_t)));
}

void audio_sdl_close(void) {
    if (dev) {
        SDL_CloseAudioDevice(dev);
        dev = 0;
    }
}

static bool audio_sdl_init(void (*mix)(int16_t *stereo, int frames)) {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "Could not start audio: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SOUND_DEVICE_HZ;
    want.format = AUDIO_S16SYS;
    want.channels = SOUND_CHANNELS;
    want.samples = 512;
    want.callback = mix ? pull : NULL;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (dev == 0) {
        fprintf(stderr, "Could not open the audio device: %s\n", SDL_GetError());
        return false;
    }
    render = mix;
    SDL_PauseAudioDevice(dev, 0);
    return true;
}

static int audio_sdl_buffered(void) {
    return SDL_GetQueuedAudioSize(dev) / (SOUND_CHANNELS * (int)sizeof(int16_t));
}

static int audio_sdl_get_desired_buffered(void) {
    return 1100;
}

static void audio_sdl_play(const uint8_t *buf, size_t bytes) {
    if (audio_sdl_buffered() < 6000) {
        SDL_QueueAudio(dev, buf, bytes);
    }
}

struct AudioAPI audio_sdl = {
    audio_sdl_init,
    audio_sdl_buffered,
    audio_sdl_get_desired_buffered,
    audio_sdl_play
};
