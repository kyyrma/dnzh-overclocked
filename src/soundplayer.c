#include <stdio.h>
#include <stdlib.h>

#include "common.h"
#include "code0/audio.h"
#include "code0/main.h"

#include "audio/playback.h"
#include "banks.h"
#include "export.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "menukit.h"
#include "subtitles.h"
#include "viewerkit.h"
#include "window.h"
#include "soundplayer.h"

#define NAME_LENGTH     MENUKIT_AMOUNT_LENGTH
#define FIRST_EFFECT    1
#define REPEAT_AFTER_MS 400
#define REPEAT_EVERY_MS 50

enum { ROW_FILTER, ROW_EFFECT, ROW_SONG, ROW_COUNT };
enum { FILTER_ALL, FILTER_SUBTITLED, FILTER_ONE_SHOT, FILTER_LOOPING };
enum { BUTTON_PLAY, BUTTON_EXPORT, BUTTON_BACK };

static const char *const sFilterNames[] = {
    [FILTER_ALL] = "ALL",
    [FILTER_SUBTITLED] = "SUBTITLED",
    [FILTER_ONE_SHOT] = "ONE-SHOT",
    [FILTER_LOOPING] = "LOOPING",
};

static const char *const sMusicNames[MUSIC_COUNT] = {
    [MUSIC_PRESENT_DAY2] = "PRESENT DAY 2",
    [MUSIC_PRESENT_DAY1] = "PRESENT DAY 1",
    [MUSIC_TITLE_SCREEN] = "TITLE SCREEN",
    [MUSIC_WESTERN1] = "WESTERN 1",
    [MUSIC_WESTERN2] = "WESTERN 2",
    [MUSIC_WESTERN_MINE_CART] = "WESTERN MINE CART",
    [MUSIC_VICTORIAN1] = "VICTORIAN 1",
    [MUSIC_VICTORIAN2] = "VICTORIAN 2",
    [MUSIC_FINAL_ALIEN_MOTHER] = "FINAL ALIEN MOTHER",
    [MUSIC_BOSS] = "BOSS",
    [MUSIC_PRESENT_DAY_BOSS_HOG] = "PRESENT DAY BOSS HOG",
    [MUSIC_TRAINING_BASE] = "TRAINING BASE",
};

/* Only the player browses in this order. Playback and WAV exports keep the game's IDs. */
static const s16 sMusicOrder[MUSIC_COUNT] = {
    MUSIC_PRESENT_DAY1,      MUSIC_PRESENT_DAY2, MUSIC_PRESENT_DAY_BOSS_HOG, MUSIC_WESTERN1,           MUSIC_WESTERN2,
    MUSIC_WESTERN_MINE_CART, MUSIC_VICTORIAN1,   MUSIC_VICTORIAN2,           MUSIC_FINAL_ALIEN_MOTHER, MUSIC_BOSS,
    MUSIC_TRAINING_BASE,     MUSIC_TITLE_SCREEN,
};

static u8 sCursor;
static MenuItem sRows[] = { MENU_TITLE_ITEM("SOUND PLAYER") };
Menu gMenuSoundPlayer = { ARRAY_COUNT(sRows), sRows, 0, 0, &sCursor };

static const MenuButton sPlay = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "PLAY", BUTTON_PLAY, .reserve = "STOP" };
static const MenuButton sStop = { { ACT_MENU_CONFIRM, MENUKIT_NO_ACTION }, "STOP", BUTTON_PLAY, .reserve = "PLAY" };
static const MenuButton sExportButton = { { ACT_MENU_EXPORT, MENUKIT_NO_ACTION }, "HOLD TO EXPORT", BUTTON_EXPORT };
static const MenuButton sBack = { { ACT_MENU_BACK, MENUKIT_NO_ACTION }, "BACK", BUTTON_BACK };

static s32 sRow;
static s32 sEffect = FIRST_EFFECT;
static s32 sEffectSpan;
static s32 sIndex;
static s32 sFilter;
static s32 *sFilteredIds;
static u32 sEffectStart;
static bool sPreviewOnRelease;
static s32 sSongIndex;
static s32 sPlayingSong = -1;
static s32 sResume;
static musHandle sEffectHandle;
static char sAmbienceName[NAME_LENGTH];
static struct {
    char report[EXPORT_REPORT_LENGTH];
    s32 row, number;
    MenuHold hold;
} sExport = { .row = -1 };
static struct {
    s32 by;
    u32 next;
} sRepeat;

/* Bypass the MusHandleAsk macro so previews stay out of demos. */
static bool is_sounding(musHandle handle)
{
    return (MusHandleAsk)(handle) > 0;
}

static bool song_plays(void)
{
    return (sPlayingSong >= 0) && is_sounding((sPlayingSong >= MUSIC_COUNT) ? gAmbientHandle : gMusicHandle);
}

static s32 selected_song(void)
{
    return sSongIndex < MUSIC_COUNT ? sMusicOrder[sSongIndex] : sSongIndex;
}

static bool row_plays(s32 row)
{
    if (row == ROW_EFFECT)
        return (sEffectHandle != 0) && is_sounding(sEffectHandle);
    return (sPlayingSong == selected_song()) && song_plays();
}

static void stop_effect(void)
{
    MusHandleStop(sEffectHandle, 0);
    sEffectHandle = 0;
}

static void play_effect(void)
{
    stop_effect();
    sEffectHandle = MusStartEffect(sEffect);
    sEffectStart = window_milliseconds();
}

static void stop_song(void)
{
    playAmbient(-1);
    playMusic(-1);
    sPlayingSong = -1;
}

static void play_song(s32 song)
{
    stop_song();
    soundplayer_start_song(song);
    sPlayingSong = song;
}

static void toggle(void)
{
    if (sRow == ROW_EFFECT)
    {
        if (row_plays(ROW_EFFECT))
            stop_effect();
        else
            play_effect();
    }
    else if (row_plays(ROW_SONG))
        stop_song();
    else
        play_song(selected_song());
}

static void select_sound(s32 index)
{
    sIndex = index;
    sEffect = (sFilter == FILTER_ALL) ? FIRST_EFFECT + index : sFilteredIds[index];
}

static void change_filter(s32 by)
{
    s32 total = soundplayer_effect_count();
    s32 count, index, id;

    if (total <= FIRST_EFFECT)
        return;
    if (!sFilteredIds)
    {
        sFilteredIds = malloc(total * sizeof(*sFilteredIds));
        if (!sFilteredIds)
            return;
    }
    stop_effect();
    do
    {
        sFilter = menukit_wrap(sFilter, ARRAY_COUNT(sFilterNames), by);
        if (sFilter == FILTER_ALL)
        {
            sEffectSpan = total - FIRST_EFFECT - 1;
            select_sound(sEffect - FIRST_EFFECT);
            return;
        }
        if (sFilter == FILTER_SUBTITLED)
            count = subtitles_list(sFilteredIds, total);
        else
        {
            count = 0;
            for (id = FIRST_EFFECT; id < total; id++)
                if (banks_effect_loops(id) == (sFilter == FILTER_LOOPING))
                    sFilteredIds[count++] = id;
        }
    } while (count == 0);

    sEffectSpan = count - 1;
    for (index = 0; index < count; index++)
        if (sFilteredIds[index] == sEffect)
            break;
    select_sound(index == count ? 0 : index);
}

/* Keyboard steps preview immediately. A drag previews just the final effect. */
static void step(s32 by)
{
    if (sRow == ROW_FILTER)
        change_filter(by);
    else if (sRow == ROW_EFFECT)
    {
        s32 index = CLAMP(sIndex + by, 0, sEffectSpan);

        if (index != sIndex)
        {
            select_sound(index);
            play_effect();
        }
    }
    else
    {
        sSongIndex = menukit_wrap(sSongIndex, soundplayer_song_count(), by);
        if (song_plays())
            play_song(selected_song());
    }
}

static s32 held_step(MenuPresses pressed, const MenuPointer *pointer)
{
    s32 by = menukit_horizontal_step(pressed);
    s32 held = (input_action_down(ACT_MENU_RIGHT) ? 1 : 0) - (input_action_down(ACT_MENU_LEFT) ? 1 : 0);
    u32 now = window_milliseconds();

    if ((pointer->row == sRow + MENUKIT_TITLE_ROWS) && (pointer->cell >= 0) && input_action_down(ACT_MENU_CLICK))
    {
        held = pointer->cell == MENU_ARROW_LEFT ? -1 : 1;
        if (pointer->pressed)
            by = held;
    }
    if (by != 0)
    {
        sRepeat.by = by;
        sRepeat.next = now + REPEAT_AFTER_MS;
        return by;
    }
    if ((held == 0) || (held != sRepeat.by))
    {
        sRepeat.by = 0;
        return 0;
    }
    if ((s32)(now - sRepeat.next) < 0)
        return 0;
    sRepeat.next = now + REPEAT_EVERY_MS;
    return held;
}

static s32 shown_number(s32 row)
{
    return (row == ROW_EFFECT) ? sEffect : selected_song();
}

static void export_shown(void)
{
    s32 playing = song_plays() ? sPlayingSong : -1;
    ExportList list = (sRow == ROW_EFFECT) ? EXPORT_SOUNDS : EXPORT_MUSIC;
    bool wrote = export_item(list, shown_number(sRow), sExport.report, sizeof(sExport.report));

    if ((playing >= 0) && (sPlayingSong < 0))
        play_song(playing);

    sExport.row = sRow;
    sExport.number = shown_number(sRow);
    viewerkit_report_export(wrote, sExport.report);
}

static const char *note(void)
{
    if ((sExport.row == sRow) && (sExport.number == shown_number(sRow)))
        return sExport.report;
    if ((sRow == ROW_SONG) && (sSongIndex < MUSIC_COUNT) && (gMusicVolume == 0))
        return "MUSIC MUTED";
    return NULL;
}

static void leave(void)
{
    stop_effect();
    playAmbient(-1);
    if (gMusicNum != sResume)
        playMusic(sResume);
    sPlayingSong = -1;
}

void soundplayer_open(const Menu *menu)
{
    s32 total = soundplayer_effect_count();

    sRow = ROW_EFFECT;
    sPreviewOnRelease = false;
    sRepeat.by = 0;
    sExport.row = -1;
    sExport.hold = (MenuHold){ 0 };
    sSongIndex = 0;
    sResume = gMusicNum;
    sPlayingSong = is_sounding(gMusicHandle) ? gMusicNum : -1;
    sEffectSpan = MAX(total - FIRST_EFFECT - 1, 0);
    sFilter = FILTER_ALL;
    select_sound(CLAMP(sEffect - FIRST_EFFECT, 0, sEffectSpan));
}

bool soundplayer_is_menu(const Menu *menu)
{
    return menu == &gMenuSoundPlayer;
}

void soundplayer_draw(const char *title, f32 flip, u8 glow)
{
    MenuButton buttons[MENUKIT_BUTTONS_MAX];
    s32 count = 0;
    f32 fraction = (f32)sIndex / MAX(sEffectSpan, 1);
    bool playing = row_plays(ROW_EFFECT);
    f32 seconds = playing && !sPreviewOnRelease ? (window_milliseconds() - sEffectStart) / 1000.0f : 0.0f;

    if (sRow == ROW_EFFECT)
        buttons[count++] = playing ? sStop : sPlay;
    else if (sRow == ROW_SONG)
        buttons[count++] = row_plays(ROW_SONG) ? sStop : sPlay;
    if (sRow != ROW_FILTER)
    {
        buttons[count] = sExportButton;
        buttons[count++].filled = menukit_get_held(&sExport.hold);
    }
    buttons[count++] = sBack;

    if (flip > 0.0f)
        subtitles_preview(sEffect, seconds, flip);
    menukit_begin(sRow + MENUKIT_TITLE_ROWS, flip, glow);
    menukit_add_header(title);
    menukit_list_begin();
    menukit_add_stepper("SOUND FILTER", sFilterNames[sFilter], sFilterNames[FILTER_SUBTITLED]);
    menukit_add_numbered_slider("PLAY SOUND", fraction, sEffect, soundplayer_effect_count() - 1, sEffectSpan == 0);
    menukit_add_stepper("PLAY MUSIC", soundplayer_song_name(selected_song()), sMusicNames[MUSIC_PRESENT_DAY_BOSS_HOG]);
    menukit_list_end();
    menukit_add_buttons(buttons, count);
    menukit_set_status(note());
    menukit_end();
}

bool soundplayer_handle_input(MenuPresses pressed)
{
    MenuInput input = menukit_read_input(pressed);
    const MenuPointer *pointer = input.pointer;
    s32 hovered = pointer->row - MENUKIT_TITLE_ROWS;
    bool declined = input.declined || (input.clicked == BUTTON_BACK);
    bool confirmed = input.confirmed || (input.clicked == BUTTON_PLAY);
    s32 by;

    if (declined)
    {
        leave();
        return true;
    }
    if (menukit_hold(&sExport.hold, pointer, ACT_MENU_EXPORT, BUTTON_EXPORT, sRow != ROW_FILTER))
    {
        export_shown();
        return false;
    }
    if (pointer->onSlider && hovered == ROW_EFFECT)
    {
        s32 index = (s32)(pointer->fraction * sEffectSpan + 0.5f);

        sRow = ROW_EFFECT;
        sRepeat.by = 0;
        if (index != sIndex)
        {
            select_sound(index);
            sPreviewOnRelease = true;
        }
        return false;
    }
    if (sPreviewOnRelease)
    {
        sPreviewOnRelease = false;
        play_effect();
    }
    if (pointer->pressed && (hovered >= 0) && (hovered < ROW_COUNT))
    {
        confirmed = confirmed || ((pointer->cell < 0) && (hovered == sRow));
        sRow = hovered;
    }
    if ((by = menukit_vertical_step(pressed)) != 0)
    {
        playSfx(SOUND_MENU_MOVE);
        sRow = menukit_wrap(sRow, ROW_COUNT, by);
    }
    else if ((by = held_step(pressed, pointer)) != 0)
        step(by);
    if (confirmed && sRow == ROW_FILTER)
        step(1);
    else if (confirmed)
        toggle();
    return false;
}

s32 soundplayer_effect_count(void)
{
    return MusFxBankNumberOfEffects(MusFxBankGetCurrent());
}

s32 soundplayer_song_count(void)
{
    return MUSIC_COUNT + AMBIENT_COUNT;
}

const char *soundplayer_song_name(s32 song)
{
    if (song < MUSIC_COUNT)
        return sMusicNames[song];
    snprintf(sAmbienceName, sizeof(sAmbienceName), "AMBIENCE %d", song - MUSIC_COUNT + 1);
    return sAmbienceName;
}

musHandle soundplayer_start_song(s32 song)
{
    if (song >= MUSIC_COUNT)
    {
        playAmbient(song - MUSIC_COUNT);
        return gAmbientHandle;
    }
    /* Training Base uses the default bank. Starting and draining the title first also
       advances the mixer to the same point as the original sound player and WAV exports. */
    if (gMusic.music[song].pbank_start == NULL)
    {
        playMusic(MUSIC_TITLE_SCREEN);
        soundplayer_hush();
    }
    playMusic(song);
    return gMusicHandle;
}

void soundplayer_hush(void)
{
    playback_hush();
    sPlayingSong = -1;
    sEffectHandle = 0;
    gMusicHandle = 0;
    gAmbientHandle = 0;
    gMusicNum = -1;
}
