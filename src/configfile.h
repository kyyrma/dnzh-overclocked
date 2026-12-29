#ifndef CONFIGFILE_H
#define CONFIGFILE_H

#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SENSITIVITY_MIN   0.01f
#define SENSITIVITY_MAX   5.0f
#define STICK_DEAD_ZONE_MAX 40
#define PAD_SENSITIVITY_MIN  25
#define PAD_SENSITIVITY_MAX  200
#define PAD_SENSITIVITY_STEP 5
#define VOLUME_LOUDEST 10
#define FOV_NARROWEST 60
#define FOV_WIDEST    110
#define FOV_STEP      5
#define GAMMA_DARKEST   5
#define GAMMA_NEUTRAL   10
#define GAMMA_BRIGHTEST 30
#define MOVE_SPEED_SLOWEST 100
#define MOVE_SPEED_FASTEST 150
#define MOVE_SPEED_STEP    5
enum { FRAME_LIMIT_AUTO, FRAME_LIMIT_CUSTOM, FRAME_LIMIT_UNLIMITED };
enum { THIRD_PERSON_CENTRED, THIRD_PERSON_LEFT, THIRD_PERSON_RIGHT };
enum { TWO_HANDED_OFF, TWO_HANDED_FIRST_PERSON, TWO_HANDED_ALWAYS };
enum { WEAPON_GROUPING_VANILLA, WEAPON_GROUPING_OVERCLOCKED };
enum { WEAPON_DROPDOWN_OFF, WEAPON_DROPDOWN_TOP_LEFT, WEAPON_DROPDOWN_BOTTOM_RIGHT };
enum { AUTO_EQUIP_OFF, AUTO_EQUIP_BETTER, AUTO_EQUIP_ALWAYS };
enum { SUBTITLES_OFF, SUBTITLES_CUTSCENES, SUBTITLES_ALL };
enum { CRT_OFF, CRT_CONSUMER, CRT_PROFESSIONAL };

#define CONFIG_PLAYERS 4

#define CONFIG_KEEP       0, true
#define CONFIG_VANILLA(v) v, false

/* Demo playback applies PLAY options. MACHINE settings stay local, but playback
   also checks the recorded music volume and input devices. */
/* clang-format off */
#define CONFIG_OPTIONS(X, PLAYERS) \
    X(BOOL,  MACHINE, Fullscreen,            "fullscreen",              true,                          CONFIG_KEEP) \
    X(UINT,  MACHINE, Monitor,               "monitor",                 0,                             CONFIG_KEEP) \
    PLAYERS(UINT, MACHINE, PlayerDevice, "device", 0, 1, 2, 3,                                         CONFIG_KEEP) \
    X(UINT,  MACHINE, WindowLines,           "window_lines",            720,                           CONFIG_KEEP) \
    X(UINT,  PLAY,    Crosshair,             "crosshair",               0,                             CONFIG_KEEP) \
    X(UINT,  PLAY,    Autoaim,               "autoaim",                 AUTOAIM_DEFAULT,               CONFIG_KEEP) \
    X(UINT,  MACHINE, MusicVolume,           "music_volume",            4,                             CONFIG_KEEP) \
    X(BOOL,  MACHINE, CustomSoundtrack,      "custom_soundtrack",       true,                          CONFIG_VANILLA(false)) \
    X(UINT,  MACHINE, SfxVolume,             "sfx_volume",              VOLUME_LOUDEST,                CONFIG_KEEP) \
    X(UINT,  MACHINE, Vibration,             "vibration",               5,                             CONFIG_KEEP) \
    X(UINT,  MACHINE, SoundMode,             "sound_mode",              CONFIG_SOUND_STEREO,           CONFIG_KEEP) \
    X(BOOL,  MACHINE, SkipIntro,             "skip_intro",              false,                         CONFIG_KEEP) \
    X(BOOL,  MACHINE, MidLevelAutosaves,     "mid_level_autosaves",     true,                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    SkipCutscenes,         "skip_cutscenes",          true,                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    Cooperative,           "cooperative",             false,                         CONFIG_KEEP) \
    X(UINT,  MACHINE, CampaignDifficulty,    "campaign_difficulty",     DIFFICULTY_NORMAL,             CONFIG_KEEP) \
    X(BOOL,  PLAY,    DifficultyBalance,     "difficulty_balance",      true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    AspectRatio,           "aspect_ratio",            ASPECT_AUTO,                   CONFIG_VANILLA(ASPECT_4_3)) \
    X(BOOL,  PLAY,    HudExpanded,           "hud_expanded",            true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    HudModernLayout,       "hud_modern_layout",       true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    ArmorOnHud,            "armor_on_hud",            true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    O2Meter,               "o2_meter",                true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    LevelStats,            "level_stats",             false,                         CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    StaticCrosshair,       "static_crosshair",        true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    ThirdPersonCamera,     "third_person_camera",     THIRD_PERSON_CENTRED,          CONFIG_VANILLA(THIRD_PERSON_CENTRED)) \
    PLAYERS(BOOL, PLAY, PlayerThirdPerson, "third_person", false, false, false, false,                 CONFIG_KEEP) \
    PLAYERS(BOOL, PLAY, PlayerStaticCrosshair, "static_crosshair", true, true, true, true,             CONFIG_VANILLA(false)) \
    PLAYERS(UINT, PLAY, PlayerAutoaim, "autoaim", 0, 0, 0, 0,                                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    AutoCenter,            "auto_center",             false,                         CONFIG_KEEP) \
    PLAYERS(BOOL, PLAY, PlayerAutoCenter, "auto_center", false, false, false, false,                   CONFIG_KEEP) \
    PLAYERS(UINT, PLAY, PlayerCrosshair, "crosshair", 0, 0, 0, 0,                                      CONFIG_KEEP) \
    X(BOOL,  PLAY,    TextureFilter,         "texture_filter",          false,                         CONFIG_VANILLA(true)) \
    X(BOOL,  PLAY,    UseReplacements,       "use_replacements",        true,                          CONFIG_VANILLA(false)) \
    X(UINT,  MACHINE, Gamma,                 "gamma",                   GAMMA_NEUTRAL,                 CONFIG_KEEP) \
    X(UINT,  MACHINE, CrtFilter,             "crt_filter",              CRT_OFF,                       CONFIG_KEEP) \
    X(BOOL,  PLAY,    FirstPersonViewmodels, "first_person_viewmodels", true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    SmoothMotion,          "smooth_motion",           true,                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    SoftFlicker,           "soft_flicker",            true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    PersistentCorpses,    "persistent_corpses",      true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    PersistentGibs,        "persistent_gibs",         true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    Gibbing,               "gibbing",                 true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    VisibleDamage,         "visible_damage",          true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    MoreVariedHeadshots,   "more_varied_headshots",   true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    DnfGlass,              "dnf_glass",               true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    RealisticPickups,      "realistic_pickups",       true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    ModernGrenades,        "modern_grenades",         true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    OverclockedBmfDeath,   "overclocked_bmf_death",   true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    NewGasEffect,          "new_gas_effect",          true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    GasNoImmunities,       "gas_no_immunities",       true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    OverclockedFreeze,     "overclocked_freeze",      true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    MoreInteractions,     "more_interactions",       true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    QuickMelee,            "quick_melee",             true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    ManualCrouch,          "manual_crouch",           true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    Walk,                  "walk",                    true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    MoveSpeed,             "move_speed",              120,                           CONFIG_VANILLA(100)) \
    X(BOOL,  PLAY,    FasterLadders,         "faster_ladders",          true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    DukeJump,              "duke3d_jump",             true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    AltFire,               "alt_fire",                true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    ScopeHold,             "scope_hold",              false,                         CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    UnderwaterWarp,        "underwater_warp",         true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    WeaponDrawSounds,      "weapon_draw_sounds",      true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    Subtitles,             "subtitles",               SUBTITLES_ALL,                 CONFIG_KEEP) \
    X(UINT,  PLAY,    MapFloors,             "map_floors",              1,                             CONFIG_KEEP) \
    X(UINT,  PLAY,    Automap,               "overhead_map",            AUTOMAP_EXPLORED,              CONFIG_VANILLA(AUTOMAP_OFF)) \
    X(UINT,  PLAY,    ObjectiveMarkers,      "objective_markers",       OBJECTIVES_ON_DEMAND,          CONFIG_VANILLA(OBJECTIVES_OFF)) \
    X(UINT,  PLAY,    WeaponGrouping,        "weapon_grouping",         WEAPON_GROUPING_OVERCLOCKED,   CONFIG_VANILLA(WEAPON_GROUPING_VANILLA)) \
    X(UINT,  PLAY,    WeaponDropdown,        "weapon_dropdown",         WEAPON_DROPDOWN_TOP_LEFT,      CONFIG_VANILLA(WEAPON_DROPDOWN_OFF)) \
    X(BOOL,  PLAY,    QuickWheels,           "quick_wheels",            true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    AutoEquip,            "auto_equip",              AUTO_EQUIP_BETTER,             CONFIG_VANILLA(AUTO_EQUIP_OFF)) \
    X(UINT,  MACHINE, LeftStickDeadZone,     "left_stick_dead_zone",    10,                            CONFIG_KEEP) \
    X(UINT,  MACHINE, RightStickDeadZone,    "right_stick_dead_zone",   15,                            CONFIG_KEEP) \
    X(UINT,  PLAY,    PadSensitivityX,       "pad_sensitivity_x",       100,                           CONFIG_KEEP) \
    X(UINT,  PLAY,    PadSensitivityY,       "pad_sensitivity_y",       100,                           CONFIG_KEEP) \
    X(BOOL,  PLAY,    PadInvertY,            "pad_invert_y",            false,                         CONFIG_KEEP) \
    X(BOOL,  PLAY,    ThirdPerson,           "third_person",            false,                         CONFIG_KEEP) \
    X(UINT,  PLAY,    TwoHandedHold,         "two_handed_hold",         TWO_HANDED_FIRST_PERSON,       CONFIG_VANILLA(TWO_HANDED_OFF)) \
    X(BOOL,  PLAY,    ViewmodelRecoil,       "viewmodel_recoil",        true,                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    AnimatedInteraction,   "animated_interaction",    true,                          CONFIG_VANILLA(false)) \
    X(UINT,  PLAY,    FovFirstPerson,        "fov_first_person",        80,                            CONFIG_KEEP) \
    X(UINT,  PLAY,    FovThirdPerson,        "fov_third_person",        60,                            CONFIG_VANILLA(60)) \
    X(UINT,  PLAY,    FovCutscene,           "fov_cutscene",            60,                            CONFIG_VANILLA(60)) \
    X(BOOL,  PLAY,    DynamicLights,         "dynamic_lights",          true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    GlowingEyes,           "glowing_eyes",            true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    Explosions3d,          "explosions_3d",           true,                          CONFIG_VANILLA(false)) \
    X(BOOL,  PLAY,    ModernHud,             "modern_hud",              true,                          CONFIG_VANILLA(false)) \
    X(UINT,  MACHINE, Antialiasing,          "antialiasing",            4,                             CONFIG_KEEP) \
    X(BOOL,  MACHINE, Vsync,                 "vsync",                   true,                          CONFIG_KEEP) \
    X(UINT,  MACHINE, FrameLimit,            "frame_limit",             FRAME_LIMIT_AUTO,              CONFIG_KEEP) \
    X(UINT,  MACHINE, FrameRate,             "frame_rate",              120,                           CONFIG_KEEP) \
    X(BOOL,  PLAY,    MouseLook,             "mouse_look",              true,                          CONFIG_KEEP) \
    X(BOOL,  PLAY,    MouseInvertY,          "mouse_invert_y",          false,                         CONFIG_KEEP) \
    X(FLOAT, PLAY,    MouseSensitivityX,     "mouse_sensitivity_x",     0.22f,                         CONFIG_KEEP) \
    X(FLOAT, PLAY,    MouseSensitivityY,     "mouse_sensitivity_y",     0.22f,                         CONFIG_KEEP)
/* clang-format on */

typedef bool         CONFIG_BOOL;
typedef unsigned int CONFIG_UINT;
typedef float        CONFIG_FLOAT;

#define X(type, scope, name, key, fallback, ...) extern CONFIG_##type config##name;
#define PLAYERS(type, scope, name, key, p1, p2, p3, p4, ...) extern CONFIG_##type config##name[CONFIG_PLAYERS];
CONFIG_OPTIONS(X, PLAYERS)
#undef X
#undef PLAYERS

void configfile_load(void);
void configfile_apply_game_preferences(void);
void configfile_swap_defaults(void);
void configfile_save(void);
void configfile_assign_keyboard(int player);
void configfile_write_demo(FILE *file);
void configfile_apply_demo(char *text);
void configfile_restore_user(void);
bool configfile_demo_uses_mouse(int player);
bool configfile_demo_uses_music(void);
bool configfile_is_vanilla(void);
void configfile_show_vanilla(bool shown);

#ifdef __cplusplus
}
#endif

#endif
