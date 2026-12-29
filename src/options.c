#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "common.h"
#include "code0/main.h"
#include "code0/3FAD0.h"
#include "code0/41940.h"
#include "code0/8E670.h"
#include "code0/viewport.h"
#include "code0/code0.h"
#include "code0/A06F0.h"
#include "code0/audio.h"
#include "code0/engine.h"
#include "code1/EB300.h"

#include "audio/soundtrack.h"
#include "bots.h"
#include "configfile.h"
#include "controls.h"
#include "coop.h"
#include "crouch.h"
#include "damage.h"
#include "demo.h"
#include "display.h"
#include "font.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "debugmenu.h"
#include "menu_game.h"
#include "menukit.h"
#include "packmenu.h"
#include "packs.h"
#include "player_state.h"
#include "port.h"
#include "samples.h"
#include "snapshot.h"
#include "window.h"
#include "options.h"

#define CHOICES_MAX       11
#define LABEL_LENGTH      40
#define FINE_STEPS        41
#define CAMERA_EASE_STEPS 24
#define RULES_FIRST_ROW   2
#define LAST_MAN_RULES    1
#define TEAM_RULES        3
#define TEAM_PLAYERS      3
#define COOP_PLAYERS      2
#define MATCH_PLAYERS_MIN 2

/* clang-format off */
#define FLAG(held)        .kind = SETTING_FLAG, .flag = &(held)
#define NUMBER(held)      .kind = SETTING_NUMBER, .number = &(held)
#define SENSITIVITY(held) .kind = SETTING_SENSITIVITY, .sensitivity = &(held)
#define WORD(held)        .kind = SETTING_WORD, .word = &(held)
#define CUSTOM(get, set)  .kind = SETTING_CUSTOM, .read = get, .write = set
#define GAME(held)        .kind = SETTING_GAME, .gameValue = &(held)
#define PREFERENCE(held, saved) GAME(held), .number = &(saved)
#define LINK(call)        .kind = SETTING_LINK, .proc = call
#define ORIGINAL_OR_OVERCLOCKED "ORIGINAL", "OVERCLOCKED"

#define FOV(held) NUMBER(held), .lowest = FOV_NARROWEST, .highest = FOV_WIDEST, .stride = FOV_STEP, \
                  .steps = ((FOV_WIDEST - FOV_NARROWEST) / FOV_STEP) + 1

#define PAD_SENSITIVITY(held) NUMBER(held), .lowest = PAD_SENSITIVITY_MIN, .highest = PAD_SENSITIVITY_MAX, \
                              .stride = PAD_SENSITIVITY_STEP, .show = show_percent, \
                              .steps = ((PAD_SENSITIVITY_MAX - PAD_SENSITIVITY_MIN) / PAD_SENSITIVITY_STEP) + 1

#define PLAYER_ROWS(n, title) \
    { title }, \
    { "INPUT DEVICE", CUSTOM(read_device, give_device), .player = n, .list = list_devices }, \
    { "VIEW", { "1ST PERSON", "3RD PERSON" }, FLAG(configPlayerThirdPerson[n]), .apply = options_apply_views }, \
    { "CROSSHAIR", NUMBER(configPlayerCrosshair[n]), .choicesFrom = &gCrosshairChoices }, \
    { "3RD PERSON CROSSHAIR", { "DYNAMIC", "STATIC" }, FLAG(configPlayerStaticCrosshair[n]) }, \
    { "AUTO-AIM", NUMBER(configPlayerAutoaim[n]), .choicesFrom = &gAutoaimChoices }, \
    { "CONTROLLER AUTO-CENTER", FLAG(configPlayerAutoCenter[n]) }
/* clang-format on */

enum { RATE_CHOICE_AUTO, RATE_CHOICE_UNLIMITED, FIRST_FIXED_RATE };

typedef enum {
    SETTING_SECTION,
    SETTING_FLAG,
    SETTING_NUMBER,
    SETTING_SENSITIVITY,
    SETTING_WORD,
    SETTING_CUSTOM,
    SETTING_GAME,
    SETTING_LINK,
} SettingKind;

/* Shared by the game menus and F2. A lone label starts a section. */
typedef struct Setting {
    const char *label;
    const char *choices[CHOICES_MAX];
    SettingKind kind;
    u16 steps;

    bool *flag;
    /* the first choice stands for true */
    bool inverted;
    unsigned int *number;
    /* NUMBER choice i means lowest + i * stride. Leave all three zero for a direct index. */
    u16 lowest, highest, stride;
    f32 *sensitivity;
    u16 *word;

    u16 (*read)(const struct Setting *setting);
    void (*write)(const struct Setting *setting, u16 value);
    /* Show the saved value even when the slider rounds it. */
    void (*show)(const struct Setting *setting, char *text);
    void (*apply)(void);
    void (*list)(struct Setting *setting);
    bool (*unavailable)(void);

    Menu *choicesFrom;
    u16 *gameValue;
    ProcPointer proc;
    Menu *submenu;
    s8 player;

    u16 shown, fallback;
    f32 defaultSensitivity;
    Menu table;
    MenuItem items[CHOICES_MAX];
} Setting;

typedef struct {
    const char *title;
    Setting *settings;
    s32 count;
    Menu *menu;
    bool menuOnly;
    MenuItem *rows;
    u8 cursor;
} Page;

static const u16 sRates[] = { 30, 60, 90, 120, 144, 165, 240 };
static const u16 sSamples[] = { 1, 2, 4, 8 };
static s32 sListedMonitors;
static char sMonitorLabels[CHOICES_MAX][LABEL_LENGTH];
static char sSizeLabels[CHOICES_MAX][LABEL_LENGTH];
static char sRateLabels[ARRAY_COUNT(sRates)][LABEL_LENGTH];
static char sSampleLabels[ARRAY_COUNT(sSamples)][LABEL_LENGTH];
static char sDeviceLabels[INPUT_PADS][LABEL_LENGTH];
static const char *const sCounts[MAXPLAYERS + 1] = { "0", "1", "2", "3", "4" };
static u16 sMatchPlayers = 1;
static u16 sMatchBots = MAXPLAYERS - 1;
static u16 sCampaignPlayers = 1;
static Config sGameDefaults;
static bool sPagesBuilt;
static bool sVanillaSwitched;
static char sAmountText[MENUKIT_AMOUNT_LENGTH];

Menu gMenuGraphics, gMenuAudio, gMenuGameplay, gMenuInterface, gMenuControls, gMenuPlayerOptions, gMenuMultiplayer;

static u16 step_of(f32 sensitivity)
{
    f32 along =
        logf(CLAMP_MIN(sensitivity, SENSITIVITY_MIN) / SENSITIVITY_MIN) / logf(SENSITIVITY_MAX / SENSITIVITY_MIN);

    return (u16)CLAMP_MAX((s32)((along * (FINE_STEPS - 1)) + 0.5f), FINE_STEPS - 1);
}

static f32 sensitivity_of(u16 step)
{
    return SENSITIVITY_MIN * powf(SENSITIVITY_MAX / SENSITIVITY_MIN, (f32)step / (FINE_STEPS - 1));
}

static void show_sensitivity(const Setting *setting, char *text)
{
    snprintf(text, MENUKIT_AMOUNT_LENGTH, "%.3f", *setting->sensitivity);
}

static void show_gamma(const Setting *setting, char *text)
{
    snprintf(text, MENUKIT_AMOUNT_LENGTH, "%.1f", (f32)*setting->number / GAMMA_NEUTRAL);
}

static void show_percent(const Setting *setting, char *text)
{
    snprintf(text, MENUKIT_AMOUNT_LENGTH, "%u%%", *setting->number);
}

static bool no_monitors(void)
{
    return sListedMonitors <= 0;
}

static void list_monitors(Setting *setting)
{
    s32 i;

    sListedMonitors = window_monitor_count();
    for (i = 0; (i < sListedMonitors) && (i < CHOICES_MAX - 1); i++)
    {
        snprintf(sMonitorLabels[i], LABEL_LENGTH, "%d: %s", i + 1, window_monitor_name(i));
        setting->choices[i] = sMonitorLabels[i];
    }
    if (no_monitors())
        setting->choices[i++] = "UNAVAILABLE";
    setting->choices[i] = NULL;
}

static void list_window_sizes(Setting *setting)
{
    s32 count = display_count_window_heights();
    s32 i;

    count = MIN(count, CHOICES_MAX - 1);
    for (i = 0; i < count; i++)
    {
        s32 height = display_get_window_height(i);

        if ((height % SCREEN_HEIGHT) == 0)
            snprintf(sSizeLabels[i], LABEL_LENGTH, "%dP (%dX)", height, height / SCREEN_HEIGHT);
        else
            snprintf(sSizeLabels[i], LABEL_LENGTH, "%dP", height);
        setting->choices[i] = sSizeLabels[i];
    }
    setting->choices[i] = NULL;
}

static u16 read_window_size(const Setting *setting)
{
    s32 count = display_count_window_heights();
    s32 i;

    for (i = 0; i < count; i++)
        if (display_get_window_height(i) == (s32)configWindowLines)
            return i;
    return 0;
}

static void write_window_size(const Setting *setting, u16 index)
{
    configWindowLines = display_get_window_height(index);
}

static u16 read_frame_rate(const Setting *setting)
{
    u16 rateIndex = 0;
    u16 i;

    if (configFrameLimit != FRAME_LIMIT_CUSTOM)
        return (configFrameLimit == FRAME_LIMIT_UNLIMITED) ? RATE_CHOICE_UNLIMITED : RATE_CHOICE_AUTO;

    for (i = 0; i < ARRAY_COUNT(sRates); i++)
        if (sRates[i] <= configFrameRate)
            rateIndex = i;
    return rateIndex + FIRST_FIXED_RATE;
}

static void write_frame_rate(const Setting *setting, u16 index)
{
    if (index == RATE_CHOICE_AUTO)
        configFrameLimit = FRAME_LIMIT_AUTO;
    else if (index == RATE_CHOICE_UNLIMITED)
        configFrameLimit = FRAME_LIMIT_UNLIMITED;
    else
    {
        configFrameLimit = FRAME_LIMIT_CUSTOM;
        configFrameRate = sRates[index - FIRST_FIXED_RATE];
    }
}

static void list_frame_rates(Setting *setting)
{
    s32 i;

    setting->choices[RATE_CHOICE_AUTO] = "AUTO";
    setting->choices[RATE_CHOICE_UNLIMITED] = "UNLIMITED";
    for (i = 0; i < ARRAY_COUNT(sRates); i++)
    {
        snprintf(sRateLabels[i], LABEL_LENGTH, "%d", sRates[i]);
        setting->choices[FIRST_FIXED_RATE + i] = sRateLabels[i];
    }
}

static u16 read_antialiasing(const Setting *setting)
{
    u16 index = 0;
    u16 i;

    for (i = 0; i < ARRAY_COUNT(sSamples); i++)
        if (sSamples[i] <= configAntialiasing)
            index = i;
    return index;
}

static void write_antialiasing(const Setting *setting, u16 index)
{
    configAntialiasing = sSamples[index];
}

static void list_antialiasing(Setting *setting)
{
    s32 i;

    setting->choices[0] = "OFF";
    for (i = 1; i < ARRAY_COUNT(sSamples); i++)
    {
        snprintf(sSampleLabels[i], LABEL_LENGTH, "%dX", sSamples[i]);
        setting->choices[i] = sSampleLabels[i];
    }
}

/* All four players' lists point at these same labels, even when a pad is replaced. */
static void refresh_device_labels(void)
{
    s32 pad;

    for (pad = 0; pad < INPUT_PADS; pad++)
    {
        const char *name = input_pad_name(pad);

        snprintf(sDeviceLabels[pad], LABEL_LENGTH, "%d: %s", pad + 1, (name != NULL) ? name : "NO PAD");
        font_to_capitals(sDeviceLabels[pad]);
    }
}

static void list_devices(Setting *setting)
{
    s32 pad;

    setting->choices[0] = "KEYBOARD";
    for (pad = 0; pad < INPUT_PADS; pad++)
        setting->choices[pad + 1] = sDeviceLabels[pad];
}

static u16 read_device(const Setting *setting)
{
    return (u16)configPlayerDevice[setting->player];
}

static void give_device(const Setting *setting, u16 device)
{
    s32 other;

    for (other = 0; other < ARRAY_COUNT(configPlayerDevice); other++)
        if (configPlayerDevice[other] == device)
            configPlayerDevice[other] = configPlayerDevice[setting->player];
    configPlayerDevice[setting->player] = device;
}

static bool is_multiplayer(void)
{
    return gPlayerCount > 1;
}

static bool *third_person_flag(s32 player)
{
    return is_multiplayer() ? &configPlayerThirdPerson[player] : &configThirdPerson;
}

static bool is_view_locked(s32 player)
{
    return player_is_in_vent(&gPlayer[player]) || crouch_is_cramped(player);
}

void options_apply_views(void)
{
    s32 player;

    if (gGameState != GAME_STATE_PLAY)
        return;

    for (player = 0; player < gPlayerCount; player++)
    {
        if (gCharacterSelect[player] != 0)
            continue;

        PLAYER_THIRD_PERSON_SETTING(&gPlayer[player]) = options_starts_third_person(player);
        if (!player_is_scoped(&gPlayer[player]) && !is_view_locked(player))
            gPlayer[player].third_person = PLAYER_THIRD_PERSON_SETTING(&gPlayer[player]);
    }
}

static void toggle_view(s32 player)
{
    bool *behind = third_person_flag(player);

    if (is_view_locked(player))
    {
        showMessage(player, "CAN'T SWITCH VIEW");
        return;
    }

    *behind = !*behind;
    options_apply_views();
    showMessage(player, *behind ? "3RD PERSON" : "1ST PERSON");
}

static bool is_fullscreen(void)
{
    return configFullscreen;
}

static bool is_cooperative(void)
{
    return configCooperative;
}

static bool is_original_aspect(void)
{
    return configAspectRatio == ASPECT_4_3;
}

static bool is_versus(void)
{
    return !configCooperative;
}

static s32 most_bots(void)
{
    return MAXPLAYERS - sMatchPlayers;
}

static u16 read_rules(const Setting *setting)
{
    return MAX(gConfig.menuIndex.select_multiplayer_gametype, RULES_FIRST_ROW) - RULES_FIRST_ROW;
}

static void write_rules(const Setting *setting, u16 rules)
{
    gConfig.menuIndex.select_multiplayer_gametype = rules + RULES_FIRST_ROW;
}

static bool can_fit_teams(void)
{
    return sMatchPlayers + sMatchBots >= TEAM_PLAYERS;
}

static u16 fit_bots(u16 bots)
{
    return CLAMP(bots, MAX(MATCH_PLAYERS_MIN - sMatchPlayers, 0), most_bots());
}

static void fit_match(void)
{
    if (configCooperative)
        sMatchPlayers = MAX(sMatchPlayers, COOP_PLAYERS);
    sMatchBots = fit_bots(sMatchBots);
    if ((read_rules(NULL) == TEAM_RULES) && !can_fit_teams())
        write_rules(NULL, 0);
}

static void list_players(Setting *setting)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sCounts); i++)
        setting->choices[i] = sCounts[i];
}

static void list_bots(Setting *setting)
{
    s32 limit = configCooperative ? 0 : most_bots();
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sCounts); i++)
        setting->choices[i] = (i <= limit) ? sCounts[i] : NULL;
}

static void list_rules(Setting *setting)
{
    static const char *const rules[] = { "DUKEMATCH", "LAST MAN STANDING", "KING OF THE HILL", "TEAM DUKEMATCH" };
    s32 i;

    for (i = 0; i < ARRAY_COUNT(rules); i++)
        setting->choices[i] = ((i != TEAM_RULES) || can_fit_teams()) ? rules[i] : NULL;
}

static bool has_no_bot_slots(void)
{
    return configCooperative || (most_bots() == 0);
}

static bool ignores_match_limits(void)
{
    return configCooperative || (read_rules(NULL) == LAST_MAN_RULES);
}

static void keep_frag_count(void)
{
    if ((gConfig.multiplayer.time_limit == 0) && (gConfig.multiplayer.frag_count == 0))
        gConfig.multiplayer.frag_count = 1;
}

static void keep_time_limit(void)
{
    if ((gConfig.multiplayer.time_limit == 0) && (gConfig.multiplayer.frag_count == 0))
        gConfig.multiplayer.time_limit = 1;
}

static void apply_split(void)
{
    if ((gGameState != GAME_STATE_PLAY) || !is_multiplayer())
        return;

    options_split_views();
    updateViewport(gScreenWidth, gScreenHeight);
}

static void list_dropdown(Setting *setting)
{
    setting->choices[0] = "OFF";
    setting->choices[1] = configHudModernLayout ? "TOP LEFT" : "BOTTOM RIGHT";
    setting->choices[2] = configHudModernLayout ? "BOTTOM RIGHT" : NULL;
}

static bool is_port_setting(const Setting *setting)
{
    return (setting->kind != SETTING_SECTION) && (setting->kind != SETTING_GAME) && (setting->kind != SETTING_LINK);
}

static u16 setting_read(const Setting *setting)
{
    switch (setting->kind)
    {
    case SETTING_FLAG:
        return *setting->flag != setting->inverted;
    case SETTING_SENSITIVITY:
        return step_of(*setting->sensitivity);
    case SETTING_NUMBER:
        if (setting->stride != 0)
            return (CLAMP(*setting->number, setting->lowest, setting->highest) - setting->lowest) / setting->stride;
        return (u16)*setting->number;
    case SETTING_WORD:
        return *setting->word;
    case SETTING_CUSTOM:
        return setting->read(setting);
    default:
        return 0;
    }
}

static unsigned int number_at(const Setting *setting, u16 value)
{
    return setting->lowest + (value * MAX(setting->stride, 1));
}

static void setting_write(const Setting *setting, u16 value)
{
    switch (setting->kind)
    {
    case SETTING_FLAG:
        *setting->flag = (value != 0) != setting->inverted;
        break;
    case SETTING_SENSITIVITY:
        *setting->sensitivity = sensitivity_of(value);
        break;
    case SETTING_NUMBER:
        *setting->number = number_at(setting, value);
        break;
    case SETTING_WORD:
        *setting->word = value;
        break;
    case SETTING_CUSTOM:
        setting->write(setting, value);
        break;
    default:
        break;
    }
    if (setting->apply != NULL)
        setting->apply();
}

static void setting_list(Setting *setting)
{
    s32 i;

    if (setting->list != NULL)
        setting->list(setting);

    MENU_ROWS(&setting->table) = NULL;
    MENU_COUNT(&setting->table) = setting->steps;
    if (setting->steps != 0)
        return;

    MENU_ROWS(&setting->table) = setting->items;
    for (i = 0; (i < CHOICES_MAX) && (setting->choices[i] != NULL); i++)
    {
        MENU_ITEM_LABEL(&setting->items[i]) = (char *)setting->choices[i];
        MENU_COUNT(&setting->table) = i + 1;
    }
}

static bool setting_toggles(const Setting *setting)
{
    return (setting->kind == SETTING_FLAG) && (setting->choices[0] == NULL);
}

static u16 setting_shown(const Setting *setting)
{
    u16 value;
    s32 count = MENU_COUNT(&setting->table);

    if (setting->choicesFrom != NULL)
        count = MENU_COUNT(setting->choicesFrom);
    else if (setting_toggles(setting))
        count = 2;

    value = setting_read(setting);
    return MIN(value, MAX(count, 1) - 1);
}

static void settle_cameras(void)
{
    s16 playing = gPlayerNum;
    s32 player, step;

    if (gGameState != GAME_STATE_PLAY)
        return;

    for (player = 0; player < gPlayerCount; player++)
    {
        if (PLAYER_SPRITE(&gPlayer[player]) < 0)
            continue;
        gPlayerNum = player;
        /* the game's camera eases a step per call, so run it until it lands on the new view */
        for (step = 0; step < CAMERA_EASE_STEPS; step++)
            updatePlayerView();
    }
    gPlayerNum = playing;
}

static Setting sGraphics[] = {
    { "DISPLAY" },
    { "DISPLAY MODE", { "WINDOWED", "FULLSCREEN" }, FLAG(configFullscreen), .apply = display_apply },
    { "MONITOR", NUMBER(configMonitor), .apply = display_apply, .list = list_monitors, .unavailable = no_monitors },
    { "ASPECT RATIO", { "AUTO", "4:3", "16:9", "21:9" }, NUMBER(configAspectRatio), .apply = display_apply },
    { "WINDOW SIZE", CUSTOM(read_window_size, write_window_size), .apply = display_apply, .list = list_window_sizes,
      .unavailable = is_fullscreen },
    { "FRAME LIMIT", CUSTOM(read_frame_rate, write_frame_rate), .apply = port_apply_frame_rate,
      .list = list_frame_rates },
    { "V-SYNC", FLAG(configVsync), .apply = port_apply_frame_rate },
    { "SMOOTH MOTION", FLAG(configSmoothMotion) },
    { "REDUCED LIGHT FLICKER", FLAG(configSoftFlicker) },
    { "GAMMA", NUMBER(configGamma), .lowest = GAMMA_DARKEST, .highest = GAMMA_BRIGHTEST, .stride = 1,
      .steps = GAMMA_BRIGHTEST - GAMMA_DARKEST + 1, .show = show_gamma },
    { "CAMERA" },
    { "VIEW", { "1ST PERSON", "3RD PERSON" }, FLAG(configThirdPerson), .apply = options_apply_views },
    { "3RD PERSON CAMERA", { "CENTERED", "LEFT", "RIGHT" }, NUMBER(configThirdPersonCamera) },
    { "TWO-HANDED GRIP", { "OFF", "1ST PERSON", "ALWAYS" }, NUMBER(configTwoHandedHold) },
    { "1ST PERSON VIEWMODELS", FLAG(configFirstPersonViewmodels) },
    { "VISUAL RECOIL", FLAG(configViewmodelRecoil) },
    { "FOV" },
    { "1ST PERSON", FOV(configFovFirstPerson) },
    { "3RD PERSON", FOV(configFovThirdPerson) },
    { "CUTSCENES", FOV(configFovCutscene) },
    { "QUALITY" },
    { "ANTI-ALIASING", CUSTOM(read_antialiasing, write_antialiasing), .list = list_antialiasing },
    { "TEXTURE FILTERING",
      { "BILINEAR", "CRISP" },
      FLAG(configTextureFilter),
      .inverted = true,
      .apply = port_apply_texture_filter },
    { "EFFECTS" },
    { "CRT FILTER", { "OFF", "CONSUMER", "PROFESSIONAL" }, NUMBER(configCrtFilter) },
    { "EXPLOSIONS", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configExplosions3d) },
    { "BMF DEATHS", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configOverclockedBmfDeath) },
    { "GAS EFFECT", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configNewGasEffect) },
    { "UNDERWATER EFFECT", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configUnderwaterWarp) },
    { "GLASS SHATTERING", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configDnfGlass) },
    { "DYNAMIC LIGHTS", FLAG(configDynamicLights) },
    { "GLOWING EYES", FLAG(configGlowingEyes) },
    { "GORE" },
    { "GIBBING", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configGibbing) },
    { "PERSISTENT CORPSES", FLAG(configPersistentCorpses) },
    { "PERSISTENT GIBS", FLAG(configPersistentGibs) },
    { "VISIBLE DAMAGE", FLAG(configVisibleDamage) },
    { "HEADSHOT VARIETY", FLAG(configMoreVariedHeadshots) },
    { "ASSET REPLACEMENTS" },
    { "USE REPLACEMENTS", FLAG(configUseReplacements), .apply = packs_apply_usage },
    { "REPLACEMENTS", LINK(_menuEnter), .submenu = &gMenuReplacements },
};

static Setting sAudio[] = {
    { "SFX VOLUME", .steps = VOLUME_LOUDEST + 1, NUMBER(configSfxVolume), .apply = audio_apply_volume },
    { "MUSIC VOLUME", .steps = VOLUME_LOUDEST + 1, NUMBER(configMusicVolume), .apply = audio_apply_volume },
    { "MODE", .choicesFrom = &gSoundChoices, PREFERENCE(gConfig.sound, configSoundMode), .apply = audio_apply_volume },
    { "SUBTITLES", { "OFF", "CUTSCENES", "ALL" }, NUMBER(configSubtitles) },
    { "WEAPON DRAW SOUNDS", FLAG(configWeaponDrawSounds) },
    { "CUSTOM SOUNDTRACK", FLAG(configCustomSoundtrack), .apply = soundtrack_apply },
};

static Setting sGameplay[] = {
    { "COMBAT" },
    { "DIFFICULTY BALANCE", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configDifficultyBalance), .apply = damage_apply },
    { "GRENADE PHYSICS", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configModernGrenades) },
    { "GAS DAMAGE", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configGasNoImmunities), .apply = damage_apply },
    { "FREEZETHROWER DAMAGE", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configOverclockedFreeze), .apply = damage_apply },
    { "AUTO-SWITCH WEAPONS", { "OFF", "BETTER", "ALWAYS" }, NUMBER(configAutoEquip) },
    { "PICKUPS", { "STATIC", "FLOATING" }, FLAG(configRealisticPickups), .inverted = true },
    { "ALT FIRE", FLAG(configAltFire) },
    { "QUICK MELEE", FLAG(configQuickMelee) },
    { "MOVEMENT" },
    { "MOVEMENT SPEED", NUMBER(configMoveSpeed), .lowest = MOVE_SPEED_SLOWEST, .highest = MOVE_SPEED_FASTEST,
      .stride = MOVE_SPEED_STEP, .steps = ((MOVE_SPEED_FASTEST - MOVE_SPEED_SLOWEST) / MOVE_SPEED_STEP) + 1,
      .show = show_percent },
    { "JUMPING", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configDukeJump) },
    { "MANUAL CROUCH", FLAG(configManualCrouch) },
    { "MANUAL WALK", FLAG(configWalk) },
    { "FAST CLIMBING", FLAG(configFasterLadders) },
    { "CUTSCENES" },
    { "SKIPPABLE CUTSCENES", FLAG(configSkipCutscenes) },
    { "SKIP STARTUP SCREENS", FLAG(configSkipIntro) },
    { "INTERACTIVITY" },
    { "ANIMATED INTERACTIONS", FLAG(configAnimatedInteraction) },
    { "MORE INTERACTIONS", FLAG(configMoreInteractions), .apply = samples_apply_interactions },
#if SNAPSHOT_SUPPORTED
    { "SAVING" },
    { "MID-LEVEL AUTOSAVES", FLAG(configMidLevelAutosaves) },
#endif
};

static Setting sInterface[] = {
    { "APPEARANCE" },
    { "INTERFACE STYLE", { "RETRO", "MODERN" }, FLAG(configModernHud) },
    { "HUD" },
    { "LAYOUT", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configHudModernLayout) },
    { "PLACEMENT", { "CENTERED", "EXPANDED" }, FLAG(configHudExpanded), .unavailable = is_original_aspect },
    { "ARMOR", { "IN INVENTORY", "ON HUD" }, FLAG(configArmorOnHud) },
    { "AIR METER", { ORIGINAL_OR_OVERCLOCKED }, FLAG(configO2Meter) },
    { "CROSSHAIR", .choicesFrom = &gCrosshairChoices, PREFERENCE(gConfig.crosshair[0], configCrosshair) },
    { "3RD PERSON CROSSHAIR", { "DYNAMIC", "STATIC" }, FLAG(configStaticCrosshair) },
    { "LEVEL STATS", FLAG(configLevelStats) },
    { "INVENTORY" },
    { "WEAPON GROUPING", { ORIGINAL_OR_OVERCLOCKED }, NUMBER(configWeaponGrouping) },
    { "WEAPON SELECTOR", NUMBER(configWeaponDropdown), .list = list_dropdown },
    { "QUICK WHEELS", FLAG(configQuickWheels) },
    { "NAVIGATION" },
    { "OBJECTIVE MARKERS", { "OFF", "ON DEMAND", "ALWAYS ON" }, NUMBER(configObjectiveMarkers) },
    { "OVERHEAD MAP", { "OFF", "EXPLORED", "WHOLE LEVEL" }, NUMBER(configAutomap) },
    { "TEXTURED MAP", .choicesFrom = &gOffOnChoices, NUMBER(configMapFloors) },
};

static Setting sControls[] = {
    { "MOUSE" },
    { "HORIZONTAL SENSITIVITY", .steps = FINE_STEPS, SENSITIVITY(configMouseSensitivityX), .show = show_sensitivity },
    { "VERTICAL SENSITIVITY", .steps = FINE_STEPS, SENSITIVITY(configMouseSensitivityY), .show = show_sensitivity },
    { "MOUSELOOK", FLAG(configMouseLook) },
    { "INVERT Y-AXIS", FLAG(configMouseInvertY) },
    { "CONTROLLER" },
    { "HORIZONTAL SENSITIVITY", PAD_SENSITIVITY(configPadSensitivityX) },
    { "VERTICAL SENSITIVITY", PAD_SENSITIVITY(configPadSensitivityY) },
    { "INVERT Y-AXIS", FLAG(configPadInvertY) },
    { "LEFT STICK DEAD ZONE", .steps = STICK_DEAD_ZONE_MAX + 1, NUMBER(configLeftStickDeadZone),
      .show = show_percent },
    { "RIGHT STICK DEAD ZONE", .steps = STICK_DEAD_ZONE_MAX + 1, NUMBER(configRightStickDeadZone),
      .show = show_percent },
    { "VIBRATION", .choicesFrom = &gSliderChoices, PREFERENCE(gConfig.rumblepak, configVibration) },
    { "AIMING" },
    { "AUTO-AIM", .choicesFrom = &gAutoaimChoices, PREFERENCE(gConfig.autoaim[0], configAutoaim) },
    { "SNIPER SCOPE", { "TOGGLE", "HOLD" }, FLAG(configScopeHold) },
    { "AUTO-CENTER", FLAG(configAutoCenter) },
    { "BINDINGS" },
    { BINDINGS_TITLE, LINK(menuBindings), .submenu = &gMenuControllerConfig },
};

static Setting sPlayer[] = {
    { "ALL PLAYERS" },
    { "FRIENDLY FIRE", .choicesFrom = &gOffOnChoices, GAME(gConfig.multiplayer.friendly_fire) },
    { "RADAR", .choicesFrom = &gOffOnChoices, GAME(gConfig.multiplayer.radar), .unavailable = is_cooperative },
    { "2P SPLIT", GAME(gConfig.multiplayer.split_2P), .apply = apply_split, .choicesFrom = &gSplit2PChoices },
    { "3P SPLIT", GAME(gConfig.multiplayer.split_3P), .apply = apply_split, .choicesFrom = &gSplit3PChoices },
    PLAYER_ROWS(0, "PLAYER ONE"),
    PLAYER_ROWS(1, "PLAYER TWO"),
    PLAYER_ROWS(2, "PLAYER THREE"),
    PLAYER_ROWS(3, "PLAYER FOUR"),
};

static Setting sMultiplayer[] = {
    { "GAME" },
    { "GAME TYPE", { "VERSUS", "CO-OP" }, FLAG(configCooperative), .apply = fit_match },
    { "RULES", CUSTOM(read_rules, write_rules), .list = list_rules, .unavailable = is_cooperative },
    { "PLAYERS", WORD(sMatchPlayers), .apply = fit_match, .list = list_players },
    { "BOTS", WORD(sMatchBots), .apply = fit_match, .list = list_bots, .unavailable = has_no_bot_slots },
    { "DIFFICULTY", { DIFFICULTY_NAMES }, PREFERENCE(gConfig.difficulty, configCampaignDifficulty),
      .unavailable = is_versus },
    { "TIME LIMIT", .choicesFrom = &gTimeLimitChoices, GAME(gConfig.multiplayer.time_limit), .apply = keep_frag_count,
      .unavailable = ignores_match_limits },
    { "FRAG COUNT", .choicesFrom = &gFragCountChoices, GAME(gConfig.multiplayer.frag_count), .apply = keep_time_limit,
      .unavailable = ignores_match_limits },
    { "SETUP" },
    { "PLAYER OPTIONS", LINK(_menuEnter), .submenu = &gMenuPlayerOptions },
    { "PLAY", LINK(menu_game_play_multiplayer) },
};

/* Each game menu needs a title row followed by one row per setting. */
#define PAGE(title, settings, menu, menuOnly) \
    { title, settings, ARRAY_COUNT(settings), menu, menuOnly, (MenuItem[ARRAY_COUNT(settings) + 1]){ 0 } }

static Page sPages[] = {
    PAGE("GRAPHICS", sGraphics, &gMenuGraphics, false),
    PAGE("AUDIO", sAudio, &gMenuAudio, false),
    PAGE("GAMEPLAY", sGameplay, &gMenuGameplay, false),
    PAGE("INTERFACE", sInterface, &gMenuInterface, false),
    PAGE("CONTROLS", sControls, &gMenuControls, false),
    PAGE("PLAYER OPTIONS", sPlayer, &gMenuPlayerOptions, true),
    PAGE("MULTIPLAYER", sMultiplayer, &gMenuMultiplayer, false),
};

static void build_pages(void)
{
    s32 page, i;

    if (sPagesBuilt)
        return;

    sPagesBuilt = true;
    for (page = 0; page < ARRAY_COUNT(sPages); page++)
    {
        Page *made = &sPages[page];

        made->rows[0] = (MenuItem)MENU_TITLE_ITEM((char *)made->title);
        MENU_ITEM_FLAGS(&made->rows[0]) = MENU_HEADING;
        for (i = 0; i < made->count; i++)
        {
            Setting *setting = &made->settings[i];
            MenuItem *row = &made->rows[i + 1];

            MENU_ITEM_LABEL(row) = (char *)setting->label;
            MENU_ITEM_CHOICES(row) = setting->choicesFrom;
            MENU_ITEM_VALUE(row) = setting->gameValue;
            MENU_ITEM_PROC(row) = setting->proc;
            MENU_ITEM_SUBMENU(row) = setting->submenu;
            if (setting->kind == SETTING_SECTION)
                MENU_ITEM_FLAGS(row) = MENU_SECTION;
            if ((setting->kind == SETTING_GAME) && (setting->choicesFrom == NULL))
            {
                setting_list(setting);
                MENU_ITEM_CHOICES(row) = &setting->table;
            }
            if (!is_port_setting(setting))
                continue;

            if (setting->choicesFrom == NULL)
                MENU_ITEM_CHOICES(row) = setting_toggles(setting) ? &gOffOnChoices : &setting->table;
            MENU_ITEM_VALUE(row) = &setting->shown;
            MENU_ITEM_BEHAVIOUR(row) = (setting->steps != 0) ? MENU_SLIDES : 0;
        }
        MENU_COUNT(made->menu) = made->count + 1;
        MENU_ROWS(made->menu) = made->rows;
        MENU_CURSOR(made->menu) = &made->cursor;
    }
}

static void refresh_rows(void)
{
    s32 page, i;

    for (page = 0; page < ARRAY_COUNT(sPages); page++)
    {
        for (i = 0; i < sPages[page].count; i++)
        {
            Setting *setting = &sPages[page].settings[i];
            bool greyed = (setting->unavailable != NULL) && setting->unavailable();

            if (!is_port_setting(setting) && (setting->unavailable == NULL))
                continue;
            MENU_ITEM_FLAGS(&sPages[page].rows[i + 1]) = greyed ? MENU_GREYED : 0;
            if (is_port_setting(setting))
                setting->shown = setting_shown(setting);
        }
    }
}

static bool is_match_setting(const Setting *setting)
{
    return (setting->word == &sMatchPlayers) || (setting->word == &sMatchBots) || (setting->read == read_rules);
}

static void rebuild_lists(void)
{
    s32 page, i;

    refresh_device_labels();
    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        for (i = 0; i < sPages[page].count; i++)
            if (is_port_setting(&sPages[page].settings[i]))
                setting_list(&sPages[page].settings[i]);
    refresh_rows();

    configfile_swap_defaults();
    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        for (i = 0; i < sPages[page].count; i++)
        {
            Setting *setting = &sPages[page].settings[i];

            if (is_port_setting(setting) && !is_match_setting(setting))
                setting->fallback = setting_shown(setting);
            if (setting->kind == SETTING_SENSITIVITY)
                setting->defaultSensitivity = *setting->sensitivity;
        }
    configfile_swap_defaults();
}

static Setting *setting_of(const u16 *value)
{
    s32 page, i;

    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        for (i = 0; i < sPages[page].count; i++)
            if (&sPages[page].settings[i].shown == value)
                return &sPages[page].settings[i];
    return NULL;
}

static Setting *game_setting_of(const u16 *value)
{
    s32 page, i;

    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        for (i = 0; i < sPages[page].count; i++)
            if (sPages[page].settings[i].gameValue == value)
                return &sPages[page].settings[i];
    return NULL;
}

static void apply_change(Setting *setting)
{
    setting_write(setting, setting->shown);
    rebuild_lists();
    if ((setting->apply == options_apply_views) || (setting->number == &configThirdPersonCamera))
        settle_cameras();
}

static void show_vanilla(bool shown)
{
    s32 page, i;

    options_open();
    configfile_show_vanilla(shown);

    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        for (i = 0; i < sPages[page].count; i++)
        {
            Setting *setting = &sPages[page].settings[i];

            if (is_port_setting(setting) && (setting->apply != NULL) && (setting_shown(setting) != setting->shown))
                setting->apply();
        }
    rebuild_lists();
    settle_cameras();
}

void options_open(void)
{
    build_pages();
    rebuild_lists();
}

void options_tick(void)
{
    if (window_monitor_count() != sListedMonitors)
        rebuild_lists();
    else
    {
        if (gCurrentMenu == &gMenuPlayerOptions)
            refresh_device_labels();
        refresh_rows();
    }
}

bool options_is_page(const Menu *menu)
{
    s32 page;

    for (page = 0; page < ARRAY_COUNT(sPages); page++)
        if (sPages[page].menu == menu)
            return true;
    return false;
}

int options_page_count(void)
{
    return ARRAY_COUNT(sPages);
}

const char *options_get_page(int page, int *count)
{
    *count = sPages[page].count;
    return sPages[page].menuOnly ? NULL : sPages[page].title;
}

bool options_get_row(int page, int entry, OptionRow *row)
{
    const Page *p = &sPages[page];
    const Setting *setting = &p->settings[entry];
    const MenuItem *item = &p->rows[entry + 1];

    if (setting->kind == SETTING_SECTION)
    {
        /* F2 skips submenu links. Skip their heading too when the section would be empty. */
        int next = entry + 1;

        while ((next < p->count) && (p->settings[next].kind == SETTING_LINK))
            next++;
        if ((next == p->count) || (p->settings[next].kind == SETTING_SECTION))
            return false;
    }
    else if (!is_port_setting(setting))
        return false;

    row->label = setting->label;
    row->value = setting->shown;
    row->disabled = (MENU_ITEM_FLAGS(item) & MENU_GREYED) != 0;
    row->choices = setting->choices;
    row->count = MENU_COUNT(&setting->table);
    if (setting->kind == SETTING_SECTION)
        row->kind = OPTION_SECTION;
    else if (MENU_ITEM_CHOICES(item) == &gOffOnChoices)
        row->kind = OPTION_SWITCH;
    else if (setting->steps != 0)
        row->kind = OPTION_SLIDER;
    else
        row->kind = OPTION_LIST;
    return true;
}

void options_set_value(int page, int entry, int value)
{
    Setting *setting = &sPages[page].settings[entry];

    /* F2 also accepts typed slider positions. Bound the signed step before narrowing it. */
    if (setting->steps != 0)
        value = CLAMP(value, 0, setting->steps - 1);
    setting->shown = value;
    apply_change(setting);
}

void options_split_views(void)
{
    s32 views = gCoop ? gPlayerCount : coop_count_views();

    g2pSplitHorz = (views == 2) && (gConfig.multiplayer.split_2P == CONFIG_2P_SPLIT_HORZ);
    g3pSplitFull = (views == 3) && (gConfig.multiplayer.split_3P != 0);
}

void options_reset_match(void)
{
    s32 pad, i;

    sMatchPlayers = 1;
    for (pad = 0; pad < INPUT_PADS; pad++)
        if ((input_pad_name(pad) != NULL) && (sMatchPlayers < MAXPLAYERS))
            sMatchPlayers++;
    sMatchBots = most_bots();
    fit_match();

    /* Match defaults depend on the controllers present when the page opens. */
    for (i = 0; i < ARRAY_COUNT(sMultiplayer); i++)
        if (is_match_setting(&sMultiplayer[i]))
            sMultiplayer[i].fallback = setting_read(&sMultiplayer[i]);
}

int options_get_match_players(void)
{
    return sMatchPlayers;
}

int options_get_match_bots(void)
{
    return sMatchBots;
}

void options_start_solo_campaign(void)
{
    sCampaignPlayers = 1;
}

void options_start_coop_campaign(void)
{
    sCampaignPlayers = sMatchPlayers;
}

int options_get_campaign_players(void)
{
    return sCampaignPlayers;
}

int options_get_autoaim(int player)
{
    return is_multiplayer() ? (int)configPlayerAutoaim[player] : gConfig.autoaim[0];
}

bool options_has_autocenter(int player)
{
    return is_multiplayer() ? configPlayerAutoCenter[player] : configAutoCenter;
}

int options_get_crosshair(int player)
{
    return is_multiplayer() ? (int)configPlayerCrosshair[player] : gConfig.crosshair[0];
}

bool options_has_static_crosshair(int player)
{
    return is_multiplayer() ? configPlayerStaticCrosshair[player] : configStaticCrosshair;
}

bool options_starts_third_person(int player)
{
    return *third_person_flag(player) && (gCheatFirstPersonConfig == CONFIG_OFF);
}

void options_toggle_view_frame(void)
{
    s32 player;

    if (gGameState != GAME_STATE_PLAY)
        return;

    for (player = 0; player < gPlayerCount; player++)
        if (input_player_pressed(player, ACT_TOGGLE_VIEW) && !player_is_dead(&gPlayer[player]))
            toggle_view(player);
}

/* the settings menus always show and change the player's own settings, so vanilla waits until they close */
void options_vanilla_frame(void)
{
    bool held = menu_game_is_settings_open() || debugmenu_is_open();

    if (demo_holds_settings())
        return;
    if (input_action_pressed(ACT_VANILLA_SWITCH))
        sVanillaSwitched = !sVanillaSwitched;
    if ((sVanillaSwitched && !held) != configfile_is_vanilla())
        show_vanilla(sVanillaSwitched && !held);
}

void options_apply_change(const u16 *value)
{
    Setting *setting = setting_of(value);

    if (setting != NULL)
    {
        apply_change(setting);
        return;
    }
    setting = game_setting_of(value);
    if (setting == NULL)
        return;
    if (setting->number != NULL)
        *setting->number = *value;
    if (setting->apply != NULL)
        setting->apply();
}

void options_remember_game_defaults(void)
{
    /* Resetting a preference kept in gConfig restores this port's default, not the game's. */
    configfile_swap_defaults();
    configfile_apply_game_preferences();
    sGameDefaults = gConfig;
    configfile_swap_defaults();
    /* Only seed the selection at startup. Saves and demo headers carry their own difficulty. */
    gConfig.difficulty = configCampaignDifficulty;
    configfile_apply_game_preferences();
    /* The game starts its audio at a fixed volume and only sets the saved one when a map or a save loads. */
    audio_apply_volume();
}

bool options_get_default(const u16 *value, u16 *fallback)
{
    size_t offset = (uintptr_t)value - (uintptr_t)&gConfig;
    Setting *setting;

    if (offset <= sizeof(gConfig) - sizeof(*value))
    {
        *fallback = *(const u16 *)((const u8 *)&sGameDefaults + offset);
        return true;
    }
    setting = setting_of(value);
    if (setting == NULL)
        return false;

    *fallback = setting->fallback;
    if ((setting->word == &sMatchPlayers) && configCooperative)
        *fallback = MAX(*fallback, COOP_PLAYERS);
    if (setting->word == &sMatchBots)
        *fallback = fit_bots(*fallback);
    if ((setting->read == read_rules) && (*fallback == TEAM_RULES) && !can_fit_teams())
        *fallback = 0;
    return true;
}

bool options_reset_slider(const u16 *value)
{
    Setting *setting = setting_of(value);

    if ((setting == NULL) || (setting->steps == 0))
        return false;
    if (setting->kind == SETTING_SENSITIVITY)
    {
        /* The default sensitivity lies between steps. */
        if (*setting->sensitivity == setting->defaultSensitivity)
            return false;
        playSfx(SOUND_MENU_MOVE);
        *setting->sensitivity = setting->defaultSensitivity;
        rebuild_lists();
        return true;
    }
    /* A custom FOV or speed can already show the default step. */
    if ((setting->kind == SETTING_NUMBER) && (setting->shown == setting->fallback) &&
        (*setting->number != number_at(setting, setting->fallback)))
    {
        playSfx(SOUND_MENU_MOVE);
        apply_change(setting);
        return true;
    }
    return false;
}

static const char *format_amount(const Setting *setting, u16 shown)
{
    if ((setting != NULL) && (setting->show != NULL))
        setting->show(setting, sAmountText);
    else if ((setting != NULL) && (setting->number != NULL))
        snprintf(sAmountText, MENUKIT_AMOUNT_LENGTH, "%u", *setting->number);
    else
        snprintf(sAmountText, MENUKIT_AMOUNT_LENGTH, "%d", shown);
    return sAmountText;
}

const char *options_format_amount(const u16 *value, u16 shown)
{
    return format_amount(setting_of(value), shown);
}

const char *options_slider_amount(int page, int entry)
{
    const Setting *setting = &sPages[page].settings[entry];

    return format_amount(setting, setting->shown);
}

s16 options_aim_target(SpriteType *spr, s16 cone, s16 shot)
{
    if ((spr->statnum == STAT_PLAYER) && (options_get_autoaim(SPRITE_OWNER(spr)) == AUTOAIM_OFF))
        return -1;
    return findAimTarget(spr, cone, shot);
}
