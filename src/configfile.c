#include <ctype.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"
#include "code1/EB300.h"
#include "automap.h"
#include "devtool.h"
#include "display.h"
#include "gamenames.h"
#include "input.h"
#include "file.h"
#include "objectives.h"
#include "configfile.h"
#include "setup/setup.h"

#define CONFIG_FILE "config.txt"
#define CONFIG_LINE_LENGTH 256
#define CONFIG_WORD_CHARS  63
#define CONFIG_WORD_LENGTH (CONFIG_WORD_CHARS + 1)
#define STRINGIZE(x)       #x
#define WORD_FORMAT(chars) "%" STRINGIZE(chars) "s"
#define WORDS_FORMAT       WORD_FORMAT(CONFIG_WORD_CHARS) " " WORD_FORMAT(CONFIG_WORD_CHARS)
#define SAVED_FLOAT_FORMAT "%s %f\n"
/* a demo replays with exactly the sensitivity it was recorded with */
#define DEMO_FLOAT_FORMAT  "%s %.9g\n"

typedef enum {
    CONFIG_TYPE_BOOL,
    CONFIG_TYPE_UINT,
    CONFIG_TYPE_FLOAT,
} ConfigType;

typedef enum {
    CONFIG_SCOPE_MACHINE,
    CONFIG_SCOPE_PLAY,
} ConfigScope;

typedef struct {
    const char *name;
    ConfigType type;
    ConfigScope scope;
    void *value;
    const InputCode *defaultBinding;
    double vanilla;
    bool keepInVanilla;
} ConfigOption;

typedef union {
    bool boolValue;
    unsigned int uintValue;
    float floatValue;
} ConfigValue;

static const size_t sValueSize[] = { sizeof(bool), sizeof(unsigned int), sizeof(float) };

#define X(type, scope, name, key, fallback, vanilla) CONFIG_##type config##name = fallback;
#define PLAYERS(type, scope, name, key, p1, p2, p3, p4, vanilla) \
    CONFIG_##type config##name[CONFIG_PLAYERS] = { p1, p2, p3, p4 };
CONFIG_OPTIONS(X, PLAYERS)
#undef X
#undef PLAYERS

static const ConfigOption sOptions[] = {
#define X(type, scope, name, key, fallback, vanilla) \
    { key, CONFIG_TYPE_##type, CONFIG_SCOPE_##scope, &config##name, NULL, vanilla },
#define PLAYERS(type, scope, name, key, p1, p2, p3, p4, vanilla) \
    { "player_1_" key, CONFIG_TYPE_##type, CONFIG_SCOPE_##scope, &config##name[0], NULL, vanilla }, \
    { "player_2_" key, CONFIG_TYPE_##type, CONFIG_SCOPE_##scope, &config##name[1], NULL, vanilla }, \
    { "player_3_" key, CONFIG_TYPE_##type, CONFIG_SCOPE_##scope, &config##name[2], NULL, vanilla }, \
    { "player_4_" key, CONFIG_TYPE_##type, CONFIG_SCOPE_##scope, &config##name[3], NULL, vanilla },
    CONFIG_OPTIONS(X, PLAYERS)
#undef X
#undef PLAYERS
#define BINDING(key, action, slot) \
    { key, CONFIG_TYPE_UINT, CONFIG_SCOPE_MACHINE, &configBinding[action][slot], &gInputDefaultBinding[action][slot], \
      CONFIG_KEEP },
#define X(id, cfg, label, b1, b2, b3) \
    BINDING("bind_" #cfg, ACT_##id, BINDING_KEY_SLOT) \
    BINDING("bind_" #cfg "_alt", ACT_##id, BINDING_ALT_SLOT) \
    BINDING("bind_" #cfg "_pad", ACT_##id, BINDING_PAD_SLOT)
    INPUT_ACTIONS(X)
#undef X
#undef BINDING
};

static ConfigValue sDefaults[ARRAY_COUNT(sOptions)];
static ConfigValue sBeforeDemo[ARRAY_COUNT(sOptions)];
static ConfigValue sBeforeVanilla[ARRAY_COUNT(sOptions)];
static bool sReadFailed;
static bool sDemoApplied, sDemoVanilla, sVanillaShown;
static unsigned int sDemoDevices[CONFIG_PLAYERS];
static unsigned int sDemoMusicVolume;
static bool sKeyboardAssigned;
static unsigned int sSavedDevices[CONFIG_PLAYERS], sAssignedDevices[CONFIG_PLAYERS];

static const ConfigOption *option_named(const char *name)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
        if (strcmp(name, sOptions[i].name) == 0)
            return &sOptions[i];
    return NULL;
}

static bool read_uint(const char *text, const ConfigOption *option, unsigned int *dest)
{
    static const struct {
        unsigned int *option;
        unsigned int last;
    } choices[] = {
        { &configAspectRatio, ASPECT_COUNT - 1 },
        { &configCampaignDifficulty, DIFFICULTY_COUNT - 1 },
        { &configThirdPersonCamera, THIRD_PERSON_RIGHT },
        { &configCrtFilter, CRT_PROFESSIONAL },
        { &configSubtitles, SUBTITLES_ALL },
        { &configMapFloors, 1 },
        { &configAutomap, AUTOMAP_WHOLE },
        { &configObjectiveMarkers, OBJECTIVES_ALWAYS },
        { &configWeaponGrouping, WEAPON_GROUPING_OVERCLOCKED },
        { &configWeaponDropdown, WEAPON_DROPDOWN_BOTTOM_RIGHT },
        { &configAutoEquip, AUTO_EQUIP_ALWAYS },
        { &configTwoHandedHold, TWO_HANDED_ALWAYS },
        { &configFrameLimit, FRAME_LIMIT_UNLIMITED },
        { &configMusicVolume, VOLUME_LOUDEST },
        { &configSfxVolume, VOLUME_LOUDEST },
    };
    const void *setting = option->value;
    char *end;
    unsigned long long value;
    s32 i;
    s32 player;

    value = strtoull(text, &end, 10);
    if ((*text == '-') || (end == text) || (*end != '\0') || (value > UINT_MAX))
        return false;

    if (option->defaultBinding != NULL)
    {
        InputCode code = (InputCode)value;

        if (((code & ~INPUT_HOLD) >= INPUT_CODE_COUNT) || ((code & INPUT_HOLD) && !input_can_hold(code & ~INPUT_HOLD)))
            return false;
    }
    if (((setting == &configSoundMode) && (value >= MENU_COUNT(&gSoundChoices))) ||
        ((setting == &configVibration) && (value >= MENU_COUNT(&gSliderChoices))) ||
        ((setting == &configAutoaim) && (value >= MENU_COUNT(&gAutoaimChoices))) ||
        ((setting == &configCrosshair) && (value >= MENU_COUNT(&gCrosshairChoices))))
        return false;
    for (i = 0; i < ARRAY_COUNT(choices); i++)
        if ((setting == choices[i].option) && (value > choices[i].last))
            return false;
    for (player = 0; player < CONFIG_PLAYERS; player++)
    {
        if ((setting == &configPlayerDevice[player]) && (value > INPUT_PADS))
            return false;
        if ((setting == &configPlayerCrosshair[player]) && (value >= MENU_COUNT(&gCrosshairChoices)))
            return false;
        if ((setting == &configPlayerAutoaim[player]) && (value >= MENU_COUNT(&gAutoaimChoices)))
            return false;
    }
    if ((setting == &configFrameRate) && ((value == 0) || (value > INT_MAX)))
        return false;
    if ((setting == &configAntialiasing) && (value > INT_MAX))
        return false;
    if ((setting == &configLeftStickDeadZone) || (setting == &configRightStickDeadZone))
        value = MIN(value, STICK_DEAD_ZONE_MAX);
    if ((setting == &configPadSensitivityX) || (setting == &configPadSensitivityY))
        value = MIN(MAX(value, PAD_SENSITIVITY_MIN), PAD_SENSITIVITY_MAX);
    if ((setting == &configFovFirstPerson) || (setting == &configFovThirdPerson) || (setting == &configFovCutscene))
        value = MIN(MAX(value, FOV_NARROWEST), FOV_WIDEST);
    if (setting == &configMoveSpeed)
        value = MIN(MAX(value, MOVE_SPEED_SLOWEST), MOVE_SPEED_FASTEST);
    if (setting == &configGamma)
        value = MIN(MAX(value, GAMMA_DARKEST), GAMMA_BRIGHTEST);
    *dest = (unsigned int)value;
    return true;
}

static void read_option(const char *name, const char *value, bool fromDemo)
{
    const ConfigOption *option = option_named(name);
    bool parsed = false;

    if (fromDemo && (strcmp(name, "vanilla") == 0))
    {
        sDemoVanilla = strcmp(value, "true") == 0;
        return;
    }
    if (option == NULL)
    {
        printf("unknown option '%s'\n", name);
        return;
    }
    if (fromDemo && (option->scope == CONFIG_SCOPE_MACHINE))
    {
        s32 i;

        /* A muted recording omits music waits, which changes the numbering of sound queries. */
        if ((option->value == &configMusicVolume) && !read_uint(value, option, &sDemoMusicVolume))
            printf("bad value for option '%s'\n", name);
        /* Mouse events carry no player. Keep their recorded owner separate from live devices. */
        for (i = 0; i < CONFIG_PLAYERS; i++)
            if ((option->value == &configPlayerDevice[i]) && !read_uint(value, option, &sDemoDevices[i]))
                printf("bad value for option '%s'\n", name);
        return;
    }

    switch (option->type)
    {
    case CONFIG_TYPE_BOOL:
        parsed = (strcmp(value, "true") == 0) || (strcmp(value, "false") == 0);
        if (parsed)
            *(bool *)option->value = (value[0] == 't');
        break;
    case CONFIG_TYPE_UINT:
        parsed = read_uint(value, option, option->value);
        break;
    case CONFIG_TYPE_FLOAT:
    {
        char *end;
        float sensitivity = strtof(value, &end);

        parsed = (*end == '\0') && (sensitivity >= SENSITIVITY_MIN) && (sensitivity <= SENSITIVITY_MAX);
        if (parsed)
            *(float *)option->value = sensitivity;
        break;
    }
    }
    if (!parsed)
        printf("bad value for option '%s'\n", name);
}

static void read_line(const char *line, bool fromDemo)
{
    char name[CONFIG_WORD_LENGTH];
    char value[CONFIG_WORD_LENGTH];
    char next;
    int words = sscanf(line, WORDS_FORMAT "%c", name, value, &next);

    if (words == 1)
        puts("error: expected value");
    else if ((words == 3) && !isspace((unsigned char)next))
        printf("value too long for option '%s'\n", name);
    else if (words >= 2)
        read_option(name, value, fromDemo);
}

static void store_values(ConfigValue *into)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
        memcpy(&into[i], sOptions[i].value, sValueSize[sOptions[i].type]);
}

static void restore_values(const ConfigValue *from)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
        memcpy(sOptions[i].value, &from[i], sValueSize[sOptions[i].type]);
}

static void write_options(FILE *file, const char *floatFormat, const ConfigValue *beforeVanilla)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
    {
        const ConfigOption *option = &sOptions[i];
        const void *value = option->value;

        if ((beforeVanilla != NULL) && !option->keepInVanilla)
            value = &beforeVanilla[i];
        if ((option->defaultBinding != NULL) && (*(const InputCode *)value == *option->defaultBinding))
            continue;

        switch (option->type)
        {
        case CONFIG_TYPE_BOOL:
            fprintf(file, "%s %s\n", option->name, *(const bool *)value ? "true" : "false");
            break;
        case CONFIG_TYPE_UINT:
            fprintf(file, "%s %u\n", option->name, *(const unsigned int *)value);
            break;
        case CONFIG_TYPE_FLOAT:
            fprintf(file, floatFormat, option->name, *(const float *)value);
            break;
        }
    }
}

/* Trade devices with the keyboard's owner until the game closes. Saving writes the previous
   assignment unless the player has changed it in the menus since. */
void configfile_assign_keyboard(int player)
{
    int owner = 0;

    while ((owner < CONFIG_PLAYERS) && (configPlayerDevice[owner] != INPUT_DEVICE_KEYBOARD))
        owner++;
    if (owner == CONFIG_PLAYERS)
        return;
    memcpy(sSavedDevices, configPlayerDevice, sizeof(sSavedDevices));
    configPlayerDevice[owner] = configPlayerDevice[player];
    configPlayerDevice[player] = INPUT_DEVICE_KEYBOARD;
    memcpy(sAssignedDevices, configPlayerDevice, sizeof(sAssignedDevices));
    sKeyboardAssigned = true;
}

void configfile_save(void)
{
    char temp[sizeof(CONFIG_FILE ".tmp.999")];
    FILE *file;
    bool assigned = sKeyboardAssigned && (memcmp(configPlayerDevice, sAssignedDevices, sizeof(sAssignedDevices)) == 0);

    if (devtool_is_headless() || sDemoApplied || sReadFailed)
        return;

    file = file_open_preferences(CONFIG_FILE, temp, sizeof(temp));
    if (file == NULL)
    {
        fprintf(stderr, "Could not create temporary file for " CONFIG_FILE "\n");
        return;
    }

    if (assigned)
        memcpy(configPlayerDevice, sSavedDevices, sizeof(sSavedDevices));
    write_options(file, SAVED_FLOAT_FORMAT, sVanillaShown ? sBeforeVanilla : NULL);
    if (assigned)
        memcpy(configPlayerDevice, sAssignedDevices, sizeof(sAssignedDevices));
    if (!file_commit_preferences(file, temp, CONFIG_FILE))
        fprintf(stderr, "Could not save " CONFIG_FILE "\n");
}

void configfile_write_demo(FILE *file)
{
    if (sVanillaShown)
        fputs("vanilla true\n", file);
    write_options(file, DEMO_FLOAT_FORMAT, NULL);
}

/* These menu rows live in gConfig, which both game initialization and a save load replace. */
void configfile_apply_game_preferences(void)
{
    gConfig.sound = configSoundMode;
    gConfig.rumblepak = configVibration;
    gConfig.autoaim[0] = configAutoaim;
    gConfig.crosshair[0] = configCrosshair;
}

void configfile_apply_demo(char *text)
{
    char *line;
    s32 i;
    s32 player;

    configfile_restore_user();
    store_values(sBeforeDemo);
    /* Missing play settings use this build's defaults. */
    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
    {
        const void *value = sOptions[i].value;

        if (sOptions[i].scope == CONFIG_SCOPE_PLAY)
            memcpy(sOptions[i].value, &sDefaults[i], sValueSize[sOptions[i].type]);
        if (value == &configMusicVolume)
            sDemoMusicVolume = sDefaults[i].uintValue;
        for (player = 0; player < CONFIG_PLAYERS; player++)
            if (value == &configPlayerDevice[player])
                sDemoDevices[player] = sDefaults[i].uintValue;
    }
    sDemoApplied = true;
    sDemoVanilla = false;

    for (line = strtok(text, "\n"); line != NULL; line = strtok(NULL, "\n"))
        read_line(line, true);
    configfile_apply_game_preferences();
}

void configfile_restore_user(void)
{
    if (!sDemoApplied)
        return;
    restore_values(sBeforeDemo);
    configfile_apply_game_preferences();
    sDemoApplied = false;
}

bool configfile_demo_uses_music(void)
{
    return sDemoMusicVolume != 0;
}

bool configfile_demo_uses_mouse(int player)
{
    return sDemoDevices[player] == INPUT_DEVICE_KEYBOARD;
}

bool configfile_is_vanilla(void)
{
    return sDemoApplied ? sDemoVanilla : sVanillaShown;
}

void configfile_show_vanilla(bool shown)
{
    s32 i;

    if (shown == sVanillaShown)
        return;
    for (i = 0; i < ARRAY_COUNT(sOptions); i++)
    {
        const ConfigOption *option = &sOptions[i];

        if (option->keepInVanilla)
            continue;
        if (!shown)
        {
            memcpy(option->value, &sBeforeVanilla[i], sValueSize[option->type]);
            continue;
        }
        memcpy(&sBeforeVanilla[i], option->value, sValueSize[option->type]);
        switch (option->type)
        {
        case CONFIG_TYPE_BOOL:
            *(bool *)option->value = (option->vanilla != 0.0);
            break;
        case CONFIG_TYPE_UINT:
            *(unsigned int *)option->value = (unsigned int)option->vanilla;
            break;
        case CONFIG_TYPE_FLOAT:
            *(float *)option->value = (float)option->vanilla;
            break;
        }
    }
    sVanillaShown = shown;
}

void configfile_swap_defaults(void)
{
    ConfigValue held[ARRAY_COUNT(sOptions)];

    store_values(held);
    restore_values(sDefaults);
    memcpy(sDefaults, held, sizeof(held));
}

void configfile_load(void)
{
    char *text, *line;
    size_t size;
    bool missing;

    store_values(sDefaults);
    text = file_read_optional(CONFIG_FILE, &size, &missing);
    if (missing)
    {
        if (setup_active())
            return; // Closing the wizard before installation must leave the folder untouched.
        configfile_save();
        return;
    }
    if ((text == NULL) || (memchr(text, 0, size) != NULL))
    {
        sReadFailed = true;
        fprintf(stderr, "Could not read " CONFIG_FILE ". Settings will not be saved.\n");
        free(text);
        return;
    }

    for (line = strtok(text, "\r\n"); line != NULL; line = strtok(NULL, "\r\n"))
    {
        if (strlen(line) >= CONFIG_LINE_LENGTH - 1)
            puts("ignoring overlong config line");
        else
            read_line(line, false);
    }
    free(text);
}
