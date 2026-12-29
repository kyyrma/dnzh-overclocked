#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/audio.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/A06F0.h"
#include "code0/code0.h"

#include "configfile.h"
#include "draw2d.h"
#include "file.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "hud.h"
#include "player_state.h"
#include "subtitles.h"

#define FILE_NAME  "data/subtitles.txt"
#define NO_LINE    (-1)
#define LOCAL_LINE (-2)

#define READ_SECONDS    1.0f
#define READ_PER_LETTER 0.05f

#define ROW_HEIGHT      9
#define ROW_LETTERS     48
#define ROW_MIDDLE_DROP 5.5f /* from the top of a row to the middle of its capitals */

#define BAR_ROW_TOP           (((CINEMA_BAR_BOTTOM + SCREEN_HEIGHT) / 2.0f) - ROW_MIDDLE_DROP)
#define TEXT_BOTTOM           183
#define TEXT_BOTTOM_OVER_NAME 133
#define TEXT_BOTTOM_OVER_BOSS 174
#define ROWS_MAX              3

typedef char Row[ROW_LETTERS + 1];

typedef struct {
    s32 sound;
    f32 seconds;
    const char *words;
} Line;

/* A falling slot counter can signal a restart of the same sound. Time captions from the subtitle tick instead. */
typedef struct {
    u16 sound;
    u16 slotTicks;
    s32 startTick;
    bool stoppedOnLoad;
} Heard;

static char *sText;
static Line *sLines;
static s32 sLineCount;
static s32 sShown = NO_LINE;
static s32 sShownSince;
static f32 sReadSeconds;
static Row sRows[ROWS_MAX];
static s32 sRowCount;
static Heard sHeard[ARRAY_COUNT(gSoundPlaces)];
static s32 sTick;

static char *trimmed(char *text)
{
    char *end;

    while ((*text == ' ') || (*text == '\t'))
        text++;
    end = text + strlen(text);
    while ((end > text) && ((end[-1] == ' ') || (end[-1] == '\t') || (end[-1] == '\r')))
        *--end = 0;
    return text;
}

static void read_row(char *row, s32 *sound)
{
    Line *line;
    char *after;

    row = trimmed(row);
    if ((*row == 0) || (*row == '#'))
        return;
    if (*row == '[')
    {
        *sound = atoi(row + 1);
        return;
    }
    if ((*sound <= 0) || (row[strlen(row) - 1] == ':'))
        return;

    line = &sLines[sLineCount++];
    line->sound = *sound;
    line->seconds = strtof(row, &after);
    line->words = trimmed(after);
}

static s32 line_at(s32 sound, f32 seconds)
{
    s32 found = NO_LINE;
    s32 i;

    for (i = 0; i < sLineCount; i++)
        if ((sLines[i].sound == sound) && (sLines[i].seconds <= seconds) &&
            ((found == NO_LINE) || (sLines[i].seconds >= sLines[found].seconds)))
            found = i;
    return found;
}

static f32 seconds_since(s32 tick)
{
    return (sTick - tick) / (f32)TICKS_PER_SECOND;
}

static bool hear(s32 place)
{
    const audioUnkStruct1 *slot = &gSoundPlaces[place];
    Heard *heard = &sHeard[place];
    u16 sound = 0;
    u16 slotTicks = 0;

    if (slot->handle != 0)
    {
        sound = SOUND_PLACE_SFX(slot);
        slotTicks = SOUND_PLACE_TICKS(slot);
    }
    if ((heard->sound != 0) && ((sound != heard->sound) || (slotTicks < heard->slotTicks)))
        heard->sound = 0;
    if ((sound != 0) && (heard->sound == 0))
    {
        heard->sound = sound;
        heard->startTick = sTick;
        heard->stoppedOnLoad = false;
    }
    heard->slotTicks = slotTicks;
    return (heard->sound != 0) && !heard->stoppedOnLoad;
}

static s32 wrap(const char *words, Row *rows)
{
    const char *from;
    s32 count;

    for (from = words, count = 0; (*from != 0) && (count < ROWS_MAX); count++)
    {
        s32 length = (s32)strlen(from);
        s32 cut = MIN(length, ROW_LETTERS);

        if (length > ROW_LETTERS)
        {
            while ((cut > 0) && (from[cut] != ' '))
                cut--;
            if (cut == 0)
                cut = ROW_LETTERS;
        }
        memcpy(rows[count], from, cut);
        rows[count][cut] = 0;
        from += cut;
        while (*from == ' ')
            from++;
    }
    return count;
}

static void show(s32 shown, const char *words)
{
    sShown = shown;
    sShownSince = sTick;
    sReadSeconds = READ_SECONDS + (strlen(words) * READ_PER_LETTER);
    sRowCount = wrap(words, sRows);
}

static bool is_wanted(void)
{
    if (configSubtitles == SUBTITLES_CUTSCENES)
        return player_is_in_cutscene(&gPlayer[gPlayerNum]);
    return configSubtitles == SUBTITLES_ALL;
}

static f32 last_row(s32 count)
{
    if (player_is_in_cutscene(&gPlayer[gPlayerNum]))
        return BAR_ROW_TOP + ((count - 1) * ROW_HEIGHT / 2.0f);
    if (gMapNameTimer > 0)
        return TEXT_BOTTOM_OVER_NAME;
    return hud_shows_boss_line() ? TEXT_BOTTOM_OVER_BOSS : TEXT_BOTTOM;
}

/* Compress the occupied IDs in place so the slider follows sound order, not file order. */
int subtitles_list(int *sounds, int total)
{
    s32 i, count = 0;

    memset(sounds, 0, total * sizeof(*sounds));
    for (i = 0; i < sLineCount; i++)
        if (sLines[i].sound < total)
            sounds[sLines[i].sound] = sLines[i].sound;
    for (i = 1; i < total; i++)
        if (sounds[i])
            sounds[count++] = i;
    return count;
}

static void draw_rows(Row *rows, s32 count, f32 top, u8 alpha)
{
    Anchor before = draw2d_anchor(SIDE_CENTRE, RISE_MIDDLE);
    s32 i;

    setTintAlpha(0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, alpha);
    for (i = 0; i < count; i++)
        font_draw_text_scaled(SCREEN_WIDTH / 2, top + i * ROW_HEIGHT, FONT_LABEL_SIZE, rows[i]);
    draw2d_restore(before);
}

void subtitles_preview(int sound, float seconds, float flip)
{
    static s32 selected, first, shown = NO_LINE;
    static Row rows[ROWS_MAX];
    static s32 count;
    s32 line;
    f32 scaleX = gViewportScaleX, scaleY = gViewportScaleY;
    f32 transX = gViewportTransX, transY = gViewportTransY;

    if (sound != selected)
    {
        selected = sound;
        for (first = 0; first < sLineCount; first++)
            if (sLines[first].sound == sound)
                break;
    }
    if (first == sLineCount)
        return;

    /* Each sound's cues are consecutive. Rewind to the opening line when playback stops. */
    line = first;
    while ((line + 1 < sLineCount) && (sLines[line + 1].sound == sound) && (sLines[line + 1].seconds <= seconds))
        line++;
    if (shown != line)
    {
        shown = line;
        count = wrap(sLines[line].words, rows);
    }

    /* The title screen has no player viewport for the HUD font. */
    gViewportScaleX = gViewportTransX = gScreenWidth / 2;
    gViewportScaleY = gViewportTransY = gScreenHeight / 2;
    draw_rows(rows, count, TEXT_BOTTOM - (count - 1) * ROW_HEIGHT, (u8)(255 * flip));
    gViewportScaleX = scaleX;
    gViewportScaleY = scaleY;
    gViewportTransX = transX;
    gViewportTransY = transY;
}

bool subtitles_busy(void)
{
    return sShown != NO_LINE;
}

void subtitles_show_local(const char *words, s32 ticks)
{
    show(LOCAL_LINE, words);
    sReadSeconds = MAX(sReadSeconds, ticks / (f32)TICKS_PER_SECOND);
}

void subtitles_load(void)
{
    size_t size, i;
    s32 rows = 1;
    s32 sound = 0;
    char *row, *next;

    free(sText);
    free(sLines);
    sLines = NULL;
    sLineCount = 0;
    sText = (char *)file_read(FILE_NAME, &size);
    if (sText == NULL)
        return;

    for (i = 0; i < size; i++)
        rows += (sText[i] == '\n');
    sLines = (Line *)malloc(sizeof(Line) * rows);
    for (row = sText; (sLines != NULL) && (row != NULL); row = next)
    {
        next = strchr(row, '\n');
        if (next != NULL)
            *next++ = 0;
        read_row(row, &sound);
    }
}

/* loading a level stops every sound, but the game's list still has them for a while after */
void subtitles_load_map(void)
{
    s32 place;

    sShown = NO_LINE;
    for (place = 0; place < ARRAY_COUNT(gSoundPlaces); place++)
        sHeard[place].stoppedOnLoad = true;
}

void subtitles_tick(void)
{
    s32 newestPlace = NO_LINE;
    s32 shown = NO_LINE;
    s32 place;
    s32 line;

    sTick++;
    if (((sShown == LOCAL_LINE) && !configMoreInteractions) ||
        ((sShown != NO_LINE) && (seconds_since(sShownSince) >= sReadSeconds)))
        sShown = NO_LINE;

    for (place = 0; place < ARRAY_COUNT(gSoundPlaces); place++)
    {
        if (!hear(place) ||
            ((newestPlace != NO_LINE) && (sHeard[place].startTick <= sHeard[newestPlace].startTick)))
            continue;
        line = line_at(sHeard[place].sound, seconds_since(sHeard[place].startTick));
        if (line != NO_LINE)
        {
            newestPlace = place;
            shown = line;
        }
    }
    if ((shown != NO_LINE) && (shown != sShown))
        show(shown, sLines[shown].words);
}

static bool visible(void)
{
    return is_wanted() && (gGameState == GAME_STATE_PLAY) && (sShown != NO_LINE) && (sRowCount > 0);
}

static f32 first_row(void)
{
    return last_row(sRowCount) - (sRowCount - 1) * ROW_HEIGHT;
}

bool subtitles_bounds(SubtitleBounds *bounds)
{
    s32 i;

    if (!visible())
        return false;
    bounds->top = first_row();
    bounds->bottom = bounds->top + sRowCount * ROW_HEIGHT;
    bounds->halfWidth = 0;
    for (i = 0; i < sRowCount; i++)
    {
        f32 halfWidth = hud_get_game_string_width(sRows[i]) * FONT_LABEL_SIZE * 0.6f;

        bounds->halfWidth = MAX(bounds->halfWidth, halfWidth);
    }
    return true;
}

void subtitles_draw(void)
{
    if (visible())
        draw_rows(sRows, sRowCount, first_row(), 0xFF);
}
