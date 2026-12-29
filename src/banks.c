#include "banks.h"

#include "asset_data.h"
#include "rom.h"
#include "code0/audio.h"
#include "ld_symbols.h"
#include "player.h"

u8 *sounds_bank0_ptr_ROM_START;
u8 *sounds_bank0_ptr_ROM_END;
u8 *sounds_bank0_wbk_ROM_START;
u8 *sounds_bank0_wbk_ROM_END;
u8 *sounds_sfx_bfx_ROM_START;
u8 *sounds_sfx_bfx_ROM_END;

/* The game copies these images into its audio buffers before starting playback.
   Keep offsets in the native pointer fields for libmus to relocate on each copy. */
typedef struct
{
    ALWaveTable wave;
    ALADPCMBook book;
    ALADPCMloop loop;
} Sample;

static void decode_sample(Sample *sample, const u8 *src, const u8 *entry, size_t offset)
{
    const u8 *book = src + read_be32(entry + 16);
    u32 loop_offset = read_be32(entry + 12);

    sample->wave.base = (void *)(uintptr_t)read_be32(entry);
    sample->wave.len = read_be32(entry + 4);
    sample->wave.type = AL_ADPCM_WAVE;
    sample->wave.waveInfo.adpcmWave.book = (void *)(offset + offsetof(Sample, book));

    sample->book.order = read_be32(book);
    sample->book.npredictors = read_be32(book + 4);
    assert(entry[8] == AL_ADPCM_WAVE && sample->book.order == 2 && sample->book.npredictors == 4);
    for (int i = 0; i < ARRAY_COUNT(sample->book.book); i++)
        sample->book.book[i] = (s16)read_be16(book + 8 + 2 * i);

    if (loop_offset)
    {
        const u8 *loop = src + loop_offset;
        sample->wave.waveInfo.adpcmWave.loop = (void *)(offset + offsetof(Sample, loop));
        sample->loop.start = read_be32(loop);
        sample->loop.end = read_be32(loop + 4);
        sample->loop.count = read_be32(loop + 8);
        for (int i = 0; i < ARRAY_COUNT(sample->loop.state); i++)
            sample->loop.state[i] = (s16)read_be16(loop + 12 + 2 * i);
    }
}

static bool read_bank(MusicInfo *info, size_t capacity, u8 **wave_end)
{
    const u8 *src = rom_next_asset(NULL);
    if (memcmp(src, "N64 PtrTablesV2", 16) != 0)
        return false;

    size_t count = read_be32(src + 32);
    const u8 *notes = src + read_be32(src + 36);
    const u8 *detune = src + read_be32(src + 40);
    const u8 *waves = src + read_be32(src + 44);
    size_t list_offset = sizeof(ptr_bank_t) + count * sizeof(Sample);
    size_t detune_offset = list_offset + count * sizeof(ALWaveTable *);
    size_t notes_offset = detune_offset + count * sizeof(float);
    size_t size = notes_offset + count;
    if (size > capacity)
        return false;

    u8 *data = asset_alloc(size);
    ptr_bank_t *bank = (void *)data;
    Sample *samples = (void *)(data + sizeof(*bank));
    ALWaveTable **list = (void *)(data + list_offset);
    memcpy(bank->header_name, src, sizeof(bank->header_name));
    bank->count = (int)count;
    bank->wave_list = (void *)list_offset;
    bank->detune = (void *)detune_offset;
    bank->basenote = (void *)notes_offset;
    memcpy(data + notes_offset, notes, count);
    /* Libmus reads the first byte of each slot before replacing it with a float. */
    memcpy(data + detune_offset, detune, count * sizeof(float));
    for (size_t i = 0; i < count; i++)
    {
        size_t offset = sizeof(*bank) + i * sizeof(Sample);
        list[i] = (void *)offset;
        decode_sample(&samples[i], src, src + read_be32(waves + i * 4), offset);
    }

    s32 length;
    const u8 *wave = rom_next_asset(&length);
    /* aud_dma.c fetches a full syn_dma_buf_size block even for the final frame. */
    info->wbank_start = asset_alloc(length + 2048);
    memcpy(info->wbank_start, wave, length);
    if (wave_end)
        *wave_end = info->wbank_start + length;
    info->pbank_start = data;
    info->pbank_end = data + size;
    return true;
}

static bool read_song(MusicInfo *info, MusicInfo bank, size_t capacity)
{
    s32 length;
    const u8 *src = rom_next_asset(&length);
    size_t channels = read_be32(src + 4);
    size_t waves = read_be32(src + 8);
    size_t table = read_be32(src + 32);
    /* The three channel lists precede the wave lookup table. The remaining
       envelopes, master track and channel streams use byte-sized commands. */
    size_t shift = sizeof(song_t) + 3 * channels * sizeof(u8 *) - table;
    size_t size = length + shift;
    if (size > capacity)
        return false;

    u8 *data = asset_alloc(size);
    song_t *song = (void *)data;
    u8 **lists = (void *)(data + sizeof(*song));
    song->version = read_be32(src);
    song->num_channels = (long)channels;
    song->num_waves = (long)waves;
    song->data_list = (void *)sizeof(*song);
    song->volume_list = (void *)(sizeof(*song) + channels * sizeof(u8 *));
    song->pbend_list = (void *)(sizeof(*song) + 2 * channels * sizeof(u8 *));
    song->env_table = (void *)(read_be32(src + 24) + shift);
    song->drum_table = (void *)(read_be32(src + 28) + shift);
    song->wave_table = (void *)(table + shift);
    song->master_track = (void *)(read_be32(src + 36) + shift);

    for (size_t i = 0; i < 3; i++)
    {
        const u8 *list = src + read_be32(src + 12 + i * 4);
        for (size_t j = 0; j < channels; j++)
        {
            u32 offset = read_be32(list + j * 4);
            if (offset)
                lists[i * channels + j] = (void *)(offset + shift);
        }
    }
    u16 *lookup = (void *)(data + table + shift);
    for (size_t i = 0; i < waves; i++)
        lookup[i] = read_be16(src + table + i * 2);
    size_t tail = table + waves * 2;
    memcpy(data + tail + shift, src + tail, length - tail);
    *info = bank;
    info->music_start = data;
    info->music_end = data + size;
    return true;
}

static bool *sEffectLoops;

static bool read_effects(void)
{
    s32 length;
    const u8 *src = rom_next_asset(&length);
    size_t count = read_be32(src);
    size_t table = read_be32(src + 20);
    size_t commands = 24 + count * 8;
    size_t shift = sizeof(fx_header_t) - commands;
    size_t size = length + shift;
    if (size > SFX_BANK_SIZE || count > ARRAY_COUNT(((fx_header_t *)0)->effects) ||
        read_be32(src + 4) > count || table < commands || table > (size_t)length)
        return false;

    u8 *data = asset_alloc(size);
    fx_header_t *fx = (void *)data;
    fx->number_of_components = (int)count;
    fx->number_of_effects = read_be32(src + 4);
    fx->num_waves = read_be32(src + 8);
    fx->wave_table = (void *)(table + shift);
    sEffectLoops = asset_alloc(count * sizeof(*sEffectLoops));
    for (size_t i = 0; i < count; i++)
    {
        const u8 *entry = src + 24 + i * 8;
        size_t start = read_be32(entry);
        size_t end = (i + 1 < count) ? read_be32(entry + 8) : table;

        if (start < commands || start > end || end > table)
            return false;
        /* In the US bank a looping effect ends with a held note (libmus length
           0x7fff, encoded ff ff) followed by STOP. A looping sample alone can
           also play for a fixed duration. */
        sEffectLoops[i] = (end - start >= 3) && (read_be16(src + end - 3) == 0xffff) && (src[end - 1] == 0x80);
        fx->effects[i].fxdata = (void *)(start + shift);
        fx->effects[i].priority = read_be32(entry + 4);
    }
    memcpy(data + sizeof(*fx), src + commands, table - commands);
    u16 *lookup = (void *)(data + table + shift);
    for (int i = 0; i < fx->num_waves; i++)
        lookup[i] = read_be16(src + table + i * 2);
    sounds_sfx_bfx_ROM_START = data;
    sounds_sfx_bfx_ROM_END = data + size;
    return true;
}

/* Packs can load before libmus has made this bank current. */
bool banks_has_effect(int id)
{
    const fx_header_t *bank = (const void *)sounds_sfx_bfx_ROM_START;

    return (id > 0) && (id < bank->number_of_effects);
}

bool banks_effect_loops(int id)
{
    return banks_has_effect(id) && sEffectLoops[id];
}

bool banks_load(void)
{
    /* ROM layout order, bound to the entries of gMusic in code0/audio.c */
    static const struct { int bank, track; } songs[] = {
        {1, MUSIC_WESTERN1}, {1, MUSIC_WESTERN2}, {2, MUSIC_WESTERN_MINE_CART},
        {3, MUSIC_PRESENT_DAY2}, {3, MUSIC_PRESENT_DAY1}, {3, MUSIC_TITLE_SCREEN},
        {3, MUSIC_PRESENT_DAY_BOSS_HOG}, {4, MUSIC_VICTORIAN1}, {4, MUSIC_VICTORIAN2},
        {5, MUSIC_BOSS}, {6, MUSIC_FINAL_ALIEN_MOTHER}
    };
    MusicInfo bank = {0};
    if (!read_bank(&bank, SFX_PBANK_SIZE, &sounds_bank0_wbk_ROM_END))
        return false;
    sounds_bank0_ptr_ROM_START = bank.pbank_start;
    sounds_bank0_ptr_ROM_END = bank.pbank_end;
    sounds_bank0_wbk_ROM_START = bank.wbank_start;
    if (!read_effects() || !read_song(&gMusic.music[MUSIC_TRAINING_BASE], (MusicInfo){0}, MUSIC_BUFFER_SIZE))
        return false;

    for (int i = 0; i < ARRAY_COUNT(songs); i++)
    {
        if ((i == 0 || songs[i].bank != songs[i - 1].bank) && !read_bank(&bank, MUSIC_PBANK_SIZE, NULL))
            return false;
        if (!read_song(&gMusic.music[songs[i].track], bank, MUSIC_BUFFER_SIZE))
            return false;
    }
    for (int i = 0; i < AMBIENT_COUNT; i++)
    {
        if (!read_bank(&bank, AMBIENT_PBANK_SIZE, NULL) ||
            !read_song(&gMusic.ambient[i], bank, AMBIENT_BUFFER_SIZE))
            return false;
    }
    return true;
}
