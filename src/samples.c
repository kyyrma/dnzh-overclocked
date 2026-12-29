#include <SDL.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code0/audio.h"
#include "code1/code1.h"

#include "audio/muffle.h"
#include "audio/playback.h"
#include "configfile.h"
#include "file.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "samples.h"

#define VOICE_MAX      12
#define FULL_VOLUME    100
#define FILE_BYTES_MAX (4 * 1024 * 1024)
/* Equal-power panning leaves a centred sound 3 dB down in each channel. */
#define CENTRE_GAIN    1.41421356f

struct Sample {
    s16 *frames;
    s32 frameCount;
    u32 id;
    Sample *next;
    char path[];
};

typedef enum { VOICE_EFFECT, VOICE_INTERACTION, VOICE_RUNNING } VoiceKind;

typedef struct {
    const Sample *sample;
    f64 sourceFrame, step;
    f32 left, right;
    Muffle muffle;
    u32 token;
    VoiceKind kind;
} Voice;

extern s32 _masterVolume;

static Voice sVoices[VOICE_MAX];
static Sample *sLoaded;
static u32 sToken;

/* Catmull-Rom interpolation */
static f32 frame_at(const Sample *sample, f64 sourceFrame)
{
    s32 whole = (s32)sourceFrame;
    f32 part = (f32)(sourceFrame - whole);
    f32 before = sample->frames[(whole > 0) ? (whole - 1) : 0];
    f32 from = sample->frames[whole];
    f32 to = sample->frames[whole + 1];
    f32 after = sample->frames[(whole + 2 < sample->frameCount) ? (whole + 2) : (whole + 1)];
    f32 a = (-0.5f * before) + (1.5f * from) - (1.5f * to) + (0.5f * after);
    f32 b = before - (2.5f * from) + (2.0f * to) - (0.5f * after);
    f32 c = (-0.5f * before) + (0.5f * to);

    return (((((a * part) + b) * part) + c) * part) + from;
}

static void voice_mix(Voice *voice, s16 *stereo, s32 frames, f32 master)
{
    f32 mono[MUFFLE_SAMPLES_MAX];
    s32 count, n, frame;

    for (; (voice->sample != NULL) && (frames > 0); stereo += n * SOUND_CHANNELS, frames -= n)
    {
        n = SDL_min(frames, MUFFLE_SAMPLES_MAX);
        for (count = 0; count < n; count++)
        {
            if ((s32)voice->sourceFrame >= voice->sample->frameCount - 1)
            {
                if (voice->kind != VOICE_RUNNING)
                {
                    voice->sample = NULL;
                    break;
                }
                voice->sourceFrame = 0.0;
            }
            mono[count] = frame_at(voice->sample, voice->sourceFrame) * master;
            voice->sourceFrame += voice->step;
        }
        muffle_run(&voice->muffle, mono, count);
        for (frame = 0; frame < count; frame++)
        {
            s16 *out = &stereo[frame * SOUND_CHANNELS];

            out[0] = clamp_s16(out[0] + (s32)(mono[frame] * voice->left));
            out[1] = clamp_s16(out[1] + (s32)(mono[frame] * voice->right));
        }
    }
}

Sample *samples_load(const char *path)
{
    SDL_RWops *file;
    SDL_AudioSpec spec;
    SDL_AudioCVT convert;
    Uint8 *wave;
    Uint32 length;
    Sample *sample;

    for (sample = sLoaded; sample != NULL; sample = sample->next)
        if (strcmp(sample->path, path) == 0)
            return sample;
    if (!file_is_asset(path))
        return NULL;
    file = SDL_RWFromFile(path, "rb");
    if ((file != NULL) && ((Uint64)SDL_RWsize(file) > FILE_BYTES_MAX))
    {
        fprintf(stderr, "%s: skipped oversized WAV (maximum %d bytes)\n", path, FILE_BYTES_MAX);
        SDL_RWclose(file);
        return NULL;
    }
    if ((file == NULL) || (SDL_LoadWAV_RW(file, 1, &spec, &wave, &length) == NULL))
    {
        fprintf(stderr, "%s: skipped, %s\n", path, SDL_GetError());
        return NULL;
    }
    if ((spec.freq <= 0) || (length == 0) ||
        (length > (Uint64)SAMPLE_SECONDS_MAX * spec.freq * spec.channels * (SDL_AUDIO_BITSIZE(spec.format) / 8)))
    {
        fprintf(stderr, "%s: expected a WAV of up to %d seconds\n", path, SAMPLE_SECONDS_MAX);
        SDL_FreeWAV(wave);
        return NULL;
    }
    sample = (Sample *)calloc(1, sizeof(Sample) + strlen(path) + 1);
    if ((sample == NULL) ||
        (SDL_BuildAudioCVT(&convert, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, 1, SOUND_DEVICE_HZ) < 0) ||
        (convert.len_mult <= 0) || (length > INT_MAX / (Uint32)convert.len_mult))
    {
        fprintf(stderr, "%s: cannot convert WAV\n", path);
        SDL_FreeWAV(wave);
        free(sample);
        return NULL;
    }
    convert.len = (int)length;
    convert.buf = (Uint8 *)malloc((size_t)length * convert.len_mult);
    if (convert.buf != NULL)
    {
        memcpy(convert.buf, wave, length);
        sample->frames = (s16 *)convert.buf;
        if (SDL_ConvertAudio(&convert) == 0)
            sample->frameCount = convert.len_cvt / (s32)sizeof(s16);
    }
    SDL_FreeWAV(wave);
    if (sample->frameCount < 2)
    {
        fprintf(stderr, "%s: cannot read WAV frames\n", path);
        free(sample->frames);
        free(sample);
        return NULL;
    }
    strcpy(sample->path, path);
    sample->id = SDL_crc32(0, sample->frames, sample->frameCount * sizeof(s16)) | 0x80000000u;
    sample->next = sLoaded;
    sLoaded = sample;
    return sample;
}

u32 samples_id(const Sample *sample)
{
    return sample->id;
}

s32 samples_ticks(const Sample *sample)
{
    return (sample->frameCount * TICKS_PER_SECOND + SOUND_DEVICE_HZ - 1) / SOUND_DEVICE_HZ;
}

static u32 start(const Sample *sample, f32 pitch, f32 volume, f32 pan, VoiceKind kind)
{
    Voice *voice = &sVoices[0];
    u32 token;
    s32 i;

    if ((sample == NULL) || (pitch <= 0.0f))
        return 0;
    if (gConfig.sound == CONFIG_SOUND_MONO)
        pan = 0.0f;
    playback_lock();
    for (i = 0; i < VOICE_MAX; i++)
    {
        if (sVoices[i].sample == NULL)
        {
            voice = &sVoices[i];
            break;
        }
        if (sVoices[i].sourceFrame > voice->sourceFrame)
            voice = &sVoices[i];
    }
    /* A waiting loop must not evict another voice and cause a restart every tick. */
    if ((kind == VOICE_RUNNING) && voice->sample)
    {
        playback_unlock();
        return 0;
    }
    token = ++sToken;
    if (!token)
        token = ++sToken;
    voice->token = token;
    voice->kind = kind;
    voice->sample = sample;
    voice->sourceFrame = 0.0;
    voice->step = pitch;
    voice->left = volume * SDL_sqrtf((1.0f - pan) * 0.5f) * CENTRE_GAIN;
    voice->right = volume * SDL_sqrtf((1.0f + pan) * 0.5f) * CENTRE_GAIN;
    SDL_zero(voice->muffle);
    playback_unlock();
    return token;
}

void samples_play(const Sample *sample, f32 pitch, f32 volume, f32 pan)
{
    start(sample, pitch, volume, pan, VOICE_EFFECT);
}

void samples_play_duketalk(const Sample *sample)
{
    start(sample, 1.0f, 1.0f, 0.0f, VOICE_INTERACTION);
}

/* The game tick stops positional bank loops when their switches lose their properties. */
void samples_apply_interactions(void)
{
    if (configMoreInteractions)
        return;
    playback_lock();
    samples_stop_prop_sounds();
    for (s32 i = 0; i < VOICE_MAX; i++)
        if (sVoices[i].kind != VOICE_EFFECT)
            sVoices[i].sample = NULL;
    playback_unlock();
}

/* Caller holds the playback lock. A stolen voice no longer matches. */
static Voice *playing(u32 token)
{
    for (s32 i = 0; i < VOICE_MAX; i++)
        if (sVoices[i].sample && (sVoices[i].token == token))
            return &sVoices[i];
    return NULL;
}

bool samples_prop_playing(PropVoice voice)
{
    bool active;

    if (!voice.wave)
        return voice.bank && (MusHandleAsk(voice.bank) != 0);
    playback_lock();
    active = playing(voice.wave) != NULL;
    playback_unlock();
    return demo_filter_sound(active) != 0;
}

void samples_stop_prop(PropVoice voice)
{
    if (voice.bank)
        MusHandleStop(voice.bank, 0);
    if (voice.wave)
    {
        Voice *active;
        playback_lock();
        active = playing(voice.wave);
        if (active)
            active->sample = NULL;
        playback_unlock();
    }
}

static u32 prop_wave(u32 token, u32 id, s16 sprite, bool looping)
{
    s32 distance, balance;
    f32 volume, pan;

    audio_sprite_position(sprite, &distance, &balance);
    volume = SDL_max(0.0f, 1.0f - distance / 16384.0f);
    pan = (balance - 128) / 128.0f;
    if (token)
    {
        Voice *active;
        playback_lock();
        active = playing(token);
        if (active)
        {
            active->left = volume * SDL_sqrtf(1.0f - pan);
            active->right = volume * SDL_sqrtf(1.0f + pan);
            if (!volume)
                active->sample = NULL;
        }
        playback_unlock();
        if (active)
            return volume ? token : 0;
    }
    if (volume)
        for (Sample *sample = sLoaded; sample; sample = sample->next)
            if (sample->id == id)
                return start(sample, 1.0f, volume, pan, looping ? VOICE_RUNNING : VOICE_INTERACTION);
    return 0;
}

PropVoice samples_play_prop(u32 id, s16 sprite)
{
    PropVoice voice = { 0 };

    if (id > UINT16_MAX)
        voice.wave = prop_wave(0, id, sprite, false);
    else if (id)
    {
        voice.bank = playSfxAtSprite((u16)id, sprite);
        samples_limit_prop_sound(voice.bank);
    }
    return voice;
}

void samples_run_prop(PropVoice *voice, u32 id, s16 sprite)
{
    if (id > UINT16_MAX)
        voice->wave = prop_wave(voice->wave, id, sprite, true);
    else
        voice->bank = audio_update_sprite_sound(voice->bank, sprite, (u16)id);
}

void samples_stop_all(void)
{
    samples_stop_prop_sounds();
    SDL_zero(sVoices);
}

void samples_mix(s16 *stereo, s32 frames)
{
    f32 master = (f32)_masterVolume / FULL_VOLUME;
    s32 i;

    samples_advance_prop_sounds(frames);
    for (i = 0; i < VOICE_MAX; i++)
    {
        if (sVoices[i].sample != NULL)
            voice_mix(&sVoices[i], stereo, frames, master);
    }
}
