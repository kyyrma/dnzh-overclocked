#include <stdio.h>
#include <string.h>

#include "common.h"
#include "libmus.h"

#include "audio/playback.h"
#include "gamedefs.h"
#include "mathutil.h"
#include "audio/render.h"

#define BLOCK_FRAMES      512
#define SAMPLE_BYTES      2
#define TAIL_SECONDS_MAX  4
#define SONG_CHANNELS_MAX 64
#define WAV_HEADER_BYTES  44
#define WAV_FORMAT_BYTES  16
#define WAV_PCM           1

static const void *sRepeated[SONG_CHANNELS_MAX];
static s32 sRepeatedCount;
static bool sListening;
static s16 sBlock[BLOCK_FRAMES * SOUND_CHANNELS];

/* WAV fields are little-endian. */
static void put(u8 *at, u32 value, s32 bytes)
{
    s32 i;

    for (i = 0; i < bytes; i++)
        at[i] = (u8)(value >> (8 * i));
}

static bool write_header(FILE *file, s32 frames)
{
    u32 bytes = (u32)frames * SOUND_CHANNELS * SAMPLE_BYTES;
    u8 header[WAV_HEADER_BYTES];

    memcpy(&header[0], "RIFF", 4);
    put(&header[4], bytes + WAV_HEADER_BYTES - 8, 4);
    memcpy(&header[8], "WAVEfmt ", 8);
    put(&header[16], WAV_FORMAT_BYTES, 4);
    put(&header[20], WAV_PCM, 2);
    put(&header[22], SOUND_CHANNELS, 2);
    put(&header[24], SOUND_GAME_HZ, 4);
    put(&header[28], SOUND_GAME_HZ * SOUND_CHANNELS * SAMPLE_BYTES, 4);
    put(&header[32], SOUND_CHANNELS * SAMPLE_BYTES, 2);
    put(&header[34], SAMPLE_BYTES * 8, 2);
    memcpy(&header[36], "data", 4);
    put(&header[40], bytes, 4);
    return (fseek(file, 0, SEEK_SET) == 0) && (fwrite(header, sizeof(header), 1, file) == 1);
}

static void fade_block(s32 done, s32 length)
{
    s32 i, channel;

    for (i = 0; i < BLOCK_FRAMES; i++)
    {
        f32 gain = CLAMP(1.0f - ((f32)(done + i) / length), 0.0f, 1.0f);

        for (channel = 0; channel < SOUND_CHANNELS; channel++)
            sBlock[(i * SOUND_CHANNELS) + channel] = (s16)(sBlock[(i * SOUND_CHANNELS) + channel] * gain);
    }
}

s32 render_to_wav(FILE *file, musHandle handle, f32 fadeSeconds, f32 capSeconds)
{
    s32 fadeFrames = MAX((s32)(fadeSeconds * SOUND_GAME_HZ), 1);
    s32 capFrames = (s32)(capSeconds * SOUND_GAME_HZ);
    s32 frames = 0;
    s32 fadeFrom = -1;
    s32 endedAt = -1;
    bool written = write_header(file, 0);

    sRepeatedCount = 0;
    sListening = true;
    while (written)
    {
        s32 playingChannels;

        playback_mix_game(sBlock, BLOCK_FRAMES);
        playingChannels = (MusHandleAsk)(handle);
        if (playingChannels == 0)
        {
            if (endedAt < 0)
                endedAt = frames;
            if (playback_is_quiet(sBlock, BLOCK_FRAMES) || ((frames - endedAt) >= TAIL_SECONDS_MAX * SOUND_GAME_HZ))
                break;
        }
        else if ((fadeFrom < 0) && ((sRepeatedCount >= playingChannels) || ((frames + fadeFrames) >= capFrames)))
            fadeFrom = frames;
        if (fadeFrom >= 0)
            fade_block(frames - fadeFrom, fadeFrames);
        written = fwrite(sBlock, sizeof(sBlock), 1, file) == 1;
        frames += BLOCK_FRAMES;
        if ((fadeFrom >= 0) && ((frames - fadeFrom) >= fadeFrames))
            break;
    }
    sListening = false;
    if (!written || !write_header(file, frames) || ferror(file))
        return -1;
    return frames;
}

void render_note_repeat(const void *channel)
{
    s32 i;

    if (!sListening)
        return;
    for (i = 0; i < sRepeatedCount; i++)
        if (sRepeated[i] == channel)
            return;
    if (sRepeatedCount < SONG_CHANNELS_MAX)
        sRepeated[sRepeatedCount++] = channel;
}
