#include <SDL.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/audio.h"
#include "code1/code1.h"
#include "static/mapinfo.h"

#include "audio/playback.h"
#include "audio/soundtrack.h"
#include "configfile.h"
#include "cutscene_skip.h"
#include "demo.h"
#include "file.h"
#include "gamedefs.h"
#include "mathutil.h"
#include "player_state.h"
#include "soundplayer.h"

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../libs/stb/stb_vorbis.c"

#define TRACK_BYTES_MAX   (16 * 1024 * 1024)
#define TRACK_REUSE_MAX   (1024 * 1024)
#define TRACK_HOLD_MAX    (16 * 1024 * 1024)
#define TRACK_SECONDS_MAX 600
#define TRACK_RATE_MAX    48000

static s16 sMap = -1;
static s16 sSong = -1;
static s16 *sMusic;
static u8 *sEncoded;
static size_t sEncodedBytes;
static s32 sFrames, sPosition, sVolume;
static bool sMono;
static bool sWaitingForPlay;

static s16 *decode_music(const char *path, const u8 *data, size_t bytes, s32 *frames)
{
    s16 *music = NULL, *block = NULL;
    SDL_AudioStream *stream = NULL;
    stb_vorbis *decoder;
    stb_vorbis_info info;
    int inputFrames = 0, blockFrames, outputBytes, bufferSamples;

    decoder = data && bytes ? stb_vorbis_open_memory(data, (int)bytes, NULL, NULL) : NULL;
    if (!decoder)
        goto done;
    info = stb_vorbis_get_info(decoder);
    if (info.channels > SOUND_CHANNELS || info.sample_rate < 8000 || info.sample_rate > TRACK_RATE_MAX)
        goto done;

    if (info.sample_rate == SOUND_GAME_HZ)
    {
        s64 expectedFrames = stb_vorbis_stream_length_in_samples64(decoder);
        s16 extra[SOUND_CHANNELS];

        if ((expectedFrames <= 0) || (expectedFrames > TRACK_SECONDS_MAX * SOUND_GAME_HZ))
            goto done;
        bufferSamples = (int)expectedFrames * SOUND_CHANNELS;
        music = malloc(bufferSamples * sizeof(s16));
        if (music == NULL)
            goto done;
        inputFrames = stb_vorbis_get_samples_short_interleaved(decoder, SOUND_CHANNELS, music, bufferSamples);
        if ((inputFrames != expectedFrames) ||
            stb_vorbis_get_samples_short_interleaved(decoder, SOUND_CHANNELS, extra, SOUND_CHANNELS) ||
            (stb_vorbis_get_error(decoder) != VORBIS__no_error))
        {
            free(music);
            music = NULL;
        }
        else
            *frames = inputFrames;
        goto done;
    }

    stream = SDL_NewAudioStream(AUDIO_S16SYS, SOUND_CHANNELS, info.sample_rate,
                                AUDIO_S16SYS, SOUND_CHANNELS, SOUND_GAME_HZ);
    if (!stream)
        goto done;
    /* SDL rounds down per block. Use a whole second when a tenth would split an input frame. */
    bufferSamples = (info.sample_rate % 10 == 0 ? info.sample_rate / 10 : info.sample_rate) * SOUND_CHANNELS;
    block = malloc(bufferSamples * sizeof(s16));
    if (!block)
        goto done;
    while ((blockFrames = stb_vorbis_get_samples_short_interleaved(decoder, SOUND_CHANNELS, block, bufferSamples)) > 0)
    {
        inputFrames += blockFrames;
        if (inputFrames > TRACK_SECONDS_MAX * info.sample_rate ||
            SDL_AudioStreamPut(stream, block, blockFrames * SOUND_CHANNELS * sizeof(s16)) < 0)
            goto done;
    }
    if (!inputFrames || stb_vorbis_get_error(decoder) != VORBIS__no_error ||
        inputFrames != stb_vorbis_stream_length_in_samples64(decoder))
        goto done;
    SDL_memset(block, 0, bufferSamples * sizeof(s16));
    if (!stb_vorbis_seek_start(decoder) ||
        !stb_vorbis_get_samples_short_interleaved(decoder, SOUND_CHANNELS, block, bufferSamples) ||
        SDL_AudioStreamPut(stream, block, bufferSamples * sizeof(s16)) < 0)
        goto done;
    outputBytes = ((s64)inputFrames * SOUND_GAME_HZ / info.sample_rate) * SOUND_CHANNELS * sizeof(s16);
    if (outputBytes <= 0 || SDL_AudioStreamAvailable(stream) < outputBytes)
        goto done;
    music = malloc(outputBytes);
    if (music && SDL_AudioStreamGet(stream, music, outputBytes) != outputBytes)
    {
        free(music);
        music = NULL;
    }
    if (music)
        *frames = outputBytes / (SOUND_CHANNELS * sizeof(s16));
done:
    free(block);
    if (stream)
        SDL_FreeAudioStream(stream);
    if (decoder)
        stb_vorbis_close(decoder);
    if (!music)
        fprintf(stderr, "%s: cannot play soundtrack, using original music\n", path);
    return music;
}

static s16 parse_song(char *text)
{
    char *name = NULL;

    if (!strncmp(text, "\xef\xbb\xbf", 3))
        text += 3;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n"))
    {
        line += strspn(line, " \t");
        if (!*line || *line == '#')
            continue;
        if (name)
            return -1;
        char *end = line + strcspn(line, "#");
        while (end > line && (end[-1] == ' ' || end[-1] == '\t'))
            end--;
        *end = 0;
        name = line;
    }
    if (!name)
        return -1;
    for (s16 song = 0; song < MUSIC_COUNT; song++)
        if (!SDL_strcasecmp(name, soundplayer_song_name(song)))
            return song;
    return -1;
}

static s16 read_song(const char *path)
{
    size_t size;
    bool missing;
    char *text = file_read_limited(path, &size, &missing, 4096);
    s16 song = text && !memchr(text, 0, size) ? parse_song(text) : -1;

    free(text);
    if (song < 0 && !missing)
        fprintf(stderr, "%s: unknown soundtrack song, using original music\n", path);
    return song;
}

void soundtrack_stop(void)
{
    free(sMusic);
    sMusic = NULL;
    free(sEncoded);
    sEncoded = NULL;
    sEncodedBytes = 0;
    sSong = -1;
    sWaitingForPlay = false;
    sMap = -1;
}

/* A restart stops all songs and then asks for the same track. Keep a small one so it need not be decoded again. */
void soundtrack_silence(void)
{
    if (!sEncoded || (size_t)sFrames * SOUND_CHANNELS * sizeof(s16) > TRACK_HOLD_MAX)
    {
        soundtrack_stop();
        return;
    }
    sMap = -1;
    sWaitingForPlay = false;
    sVolume = 0;
}

static void rewind_track(void)
{
    sWaitingForPlay = sMusic != NULL || sSong >= 0;
    sPosition = 0;
    sVolume = 0;
}

void soundtrack_load(s16 map)
{
    char path[64];
    u8 *data = NULL;
    size_t bytes = 0;
    s16 *music = NULL;
    s16 song = -1;
    s32 frames = 0;
    bool missing;

    if (configCustomSoundtrack && map >= 0 && map < TOTAL_MAP_COUNT)
    {
        snprintf(path, sizeof(path), "music/%d.ogg", map);
        data = file_read_limited(path, &bytes, &missing, TRACK_BYTES_MAX);
        if (!missing)
        {
            playback_lock();
            if (data && sEncoded && bytes == sEncodedBytes && !memcmp(data, sEncoded, bytes))
            {
                sMap = map;
                rewind_track();
                playback_unlock();
                free(data);
                return;
            }
            if (sMap < 0)
                soundtrack_stop();
            playback_unlock();
            music = decode_music(path, data, bytes, &frames);
        }
        if (missing && !demo_holds_settings() && map != MAP_PROBING_THE_DEPTHS)
        {
            snprintf(path, sizeof(path), "music/%d.txt", map);
            song = read_song(path);
        }
    }
    playback_lock();
    soundtrack_stop();
    sMap = map;
    sMusic = music;
    sSong = song;
    sFrames = frames;
    if (music && bytes <= TRACK_REUSE_MAX)
    {
        sEncoded = data;
        sEncodedBytes = bytes;
        data = NULL;
    }
    rewind_track();
    playback_unlock();
    free(data);
}

void soundtrack_tick(void)
{
    /* Opening cameras are triggered after the map loads. Hold the first sample
       until the camera releases the player, then leave later cutscenes alone. */
    if (!sWaitingForPlay || !cutscene_skip_is_level_settled() || cutscene_skip_is_reloading() ||
        player_is_in_cutscene(&gPlayer[0]))
        return;

    playback_lock();
    sWaitingForPlay = false;
    playback_unlock();
}

s16 soundtrack_song(s16 original)
{
    if (sSong < 0)
        return original;
    return sWaitingForPlay ? -1 : sSong;
}

void soundtrack_apply(void)
{
    if (sMap >= 0)
    {
        soundtrack_load(sMap);
        audio_apply_volume();
    }
    else if (!configCustomSoundtrack)
    {
        playback_lock();
        soundtrack_stop();
        playback_unlock();
    }
}

bool soundtrack_set_volume(s32 percent)
{
    if (sMap < 0 || !sMusic)
        return false;
    playback_lock();
    sVolume = percent;
    sMono = gConfig.sound == CONFIG_SOUND_MONO;
    playback_unlock();
    return true;
}

void soundtrack_mix(s16 *stereo, s32 frames)
{
    if (!sMusic || sWaitingForPlay || !sVolume)
        return;
    for (s32 i = 0; i < frames; i++)
    {
        s32 left = sMusic[2 * sPosition];
        s32 right = sMusic[2 * sPosition + 1];
        if (sMono)
            left = right = (left + right) / 2;
        stereo[2 * i] = clamp_s16(stereo[2 * i] + left * sVolume / 100);
        stereo[2 * i + 1] = clamp_s16(stereo[2 * i + 1] + right * sVolume / 100);
        if (++sPosition == sFrames)
            sPosition = 0;
    }
}
