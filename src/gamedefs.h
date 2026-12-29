#ifndef GAMEDEFS_H
#define GAMEDEFS_H

#include "common.h"

/* the game and its clock */

enum {
    GAME_STATE_CHECK_CONTROLLERS = 0,
    GAME_STATE_TITLE = 1,
    GAME_STATE_PLAY = 3,
    GAME_STATE_TRANSITION = 6,
    GAME_STATE_LOGOS = 8,
    GAME_STATE_CAROUSEL = 10,
    GAME_STATE_MATCH_CAROUSEL = 11
};

#define TICKS_PER_SECOND  30
#define RETRACES_PER_TICK 2

enum { GAME_TYPE_KING = 3, GAME_TYPE_TEAM = 4 };

enum { DIFFICULTY_EASY, DIFFICULTY_NORMAL, DIFFICULTY_HARD, DIFFICULTY_DAMN, DIFFICULTY_COUNT };
#define DIFFICULTY_NAMES "CLOBBERING TIME", "HAIL TO THE KING", "SEE YOU IN HELL", "DAMN I'M GOOD"

/* columns of the game's damage tables, by what a weapon does. Direct damage has none. */
enum { ATTACK_UNKNOWN = -1, ATTACK_FREEZE = 10, ATTACK_GAS = 22 };

#define FADE_THEN_RELOAD_MAP 2

/* gMapLoadRequest above 1, which is a plain load */
#define MAP_LOAD_NEXT_DEMO   2
#define MAP_LOAD_RECORD_DEMO 3
#define MAP_LOAD_FIRST_DEMO  4

#define LEVEL_EXIT_IDLE (-1)

#define OBJECTIVE_CURRENT 'C'
#define OBJECTIVE_DONE    'D'

/* angles and map units */

#define ANGLE_FULL_TURN        2048
#define ANGLE_HALF_TURN        1024
#define ANGLE_QUARTER_TURN     512
#define ANGLE_MASK             0x7FF
#define SINE_SHIFT             14
#define SINE_ONE               (1 << SINE_SHIFT)
#define ANGLE_PER_DEGREE       (ANGLE_FULL_TURN / 360.0f)
#define DEGREES_PER_RADIAN     (180.0f / PI)
#define RADIANS_PER_DEGREE     (PI / 180.0f)
#define RADIANS_PER_ANGLE      (PI / ANGLE_HALF_TURN)
#define ANGLE_PER_RADIAN       (ANGLE_HALF_TURN / PI)
#define DEGREES_PER_ANGLE      (180.0f / ANGLE_HALF_TURN)
#define FULL_TURN_DEGREES      360.0f
#define HALF_TURN_DEGREES      180.0f
#define QUARTER_TURN_DEGREES   90.0f
#define FULL_TURN_RADIANS      (2.0f * PI)
#define POSE_FULL_TURN         65536.0f
#define DEGREES_PER_POSE_ANGLE (360.0f / POSE_FULL_TURN)

#define XY_PER_UNIT       4.0f
#define HEIGHT_PER_UNIT   64.0f
#define HEIGHT_PER_LENGTH 16
#define WORLD_PER_MAP_XY  2 /* world units per unit of gMapXpos and of a floor vertex */
#define WORLD_PER_MAP_Z   32
#define JOINT_SCALE       50.0f /* from skeleton joints to model units */

/* the view and the screen */

#define FULL_VIEW_ZOOM    256.0f
#define FULL_VIEW_DEGREES 60.0f
#define ORIGINAL_ASPECT   (4.0f / 3.0f)

/* a cutscene's letterbox bars, in 240p lines */
#define CINEMA_BAR_TOP    28
#define CINEMA_BAR_BOTTOM 194

/* the RDP takes screen coordinates in 10.2 fixed point */
#define RDP_SUBPIXELS 4

#define SCREEN_FLASH_WHOLE 4

/* drawHudTile flags */
#define HUD_TILE_FLIP_X 4
#define HUD_TILE_FLIP_Y 8

/* the drawTileScaled flag for a box that reaches its last row, which the game's own callers leave short */
#define TILE_FILL 16

/* drawScreenImage draws a picture this many rows above its y */
#define SPRITE_TOP_INSET 16

/* drawString's widths, which the game writes inline where it centres a string */
#define GAME_SPACE_WIDTH       7
#define GAME_WIDE_WIDTH        12
#define GAME_NARROW_WIDTH      4
#define GAME_PUNCTUATION_WIDTH 3
#define GAME_GLYPH_WIDTH       9

#define GAME_CENTRED_X (-1)

#define GAME_ALIGN_CENTRE 1
#define GAME_ALIGN_RIGHT  2

#define GAME_FONT_SCREEN 0

/* the player */

#define PLAYER_FLOOR_GAP   0x2700
#define PLAYER_CEILING_GAP 0x400
#define PLAYER_EYE_LEVEL   0x2A00
#define PLAYER_JUMP_TOP    0x3700

#define STANDING_HEIGHT   0x3900
#define CROUCHED_HEIGHT   0x1300
#define HEIGHT_PER_REPEAT 228
#define HEAD_MARGIN       128
#define IDLE_TAUNT_TICKS  450
#define PLAYER_GRAVITY    0x100
#define NO_CAMERA         (-1)
#define NO_JUMP           (-1)

#define PLAYER_CRAWL_SLOWDOWN      3
#define PLAYER_DIVE_STEP           0x101
#define PLAYER_DIVE_MAX            0x800
#define JUMP_STANDING_WINDUP_TICKS 27
#define ANIM_BLEND_TICKS           10

enum {
    STRIDE_FORWARD = 1,
    STRIDE_BACK = 2,
    STRIDE_RIGHT = 4,
    STRIDE_LEFT = 8,
    STRIDE_ANY = STRIDE_FORWARD | STRIDE_BACK | STRIDE_RIGHT | STRIDE_LEFT,
};

#define CAMERA_STANDING_REACH 1524 /* the third-person camera's distance behind a standing player */
#define CAMERA_RUNNING_REACH  2048
#define RESPAWN_HEALTH        100
#define LOOK_PITCH_LIMIT      506 /* how far the first-person view pitches up or down, in angle units */
#define STICK_LOOK_DEGREES    53.0f /* original stick limit retained for the third-person orbit */

#define CUTSCENE_CAMERA 0x800

enum { CHARACTER_SELECT_DONE, CHARACTER_SELECT_SKIN, CHARACTER_SELECT_TEAM };

#define SKIN_COUNT 32
#define TEAM_COUNT 2

/* The game's search for the nearest player measures height from a point this far below the player's eye, and
   counts it for a sixteenth of what it counts length. The game's code does not say what the point is. */
#define NEAREST_PLAYER_BELOW_EYE_Z_UNITS 7168
#define NEAREST_PLAYER_HEIGHT_SHIFT      4

#define DEATH_STATE_CRUSHED  3
#define DEATH_STATE_TIME_UP  4
#define DEATH_STATE_SCRIPTED 0xFF

/* the slots of the game's per-player button table that input_game_action answers */
enum {
    GAME_ACTION_JUMP = 0,
    GAME_ACTION_FIRE = 2,
    GAME_ACTION_PREV_WEAPON = 5,
    GAME_ACTION_NEXT_WEAPON = 6,
    GAME_ACTION_PREV_ITEM = 7,
    GAME_ACTION_NEXT_ITEM = 8,
    GAME_ACTION_USE = 9,
    GAME_ACTION_USE_ITEM = 10,
    GAME_ACTION_FORWARD = 11,
    GAME_ACTION_BACK = 12,
    GAME_ACTION_STRAFE_LEFT = 13,
    GAME_ACTION_STRAFE_RIGHT = 14,
};

/* sprites */

#define XREPEAT_FULL_SIZE 64
#define SPRITE_FADED      0xFF

/* past its limit of effects the game refuses a new one only once fewer than this many sprites are free */
#define SPRITES_KEPT_FOR_GAMEPLAY 200

enum {
    STAT_ENEMY = 1,
    STAT_ASLEEP = 2,
    STAT_EFFECTOR = 3,
    STAT_THROWN = 4,
    STAT_PLAYER = 10,
    STAT_ACTOR_WAITING = 20,
    STAT_CORPSE = 53,
    STAT_CART_PART = 60,
    STAT_DAMAGEABLE = 65,
    STAT_DAMAGE_SOURCE = 72,
    STAT_GIBS = 94,
    STAT_RELAY = 106,
    STAT_SWITCH = 108,
    STAT_VIEWSCREEN_CAMERA = 114,
    STAT_CAMERA_CUT = 116,
    STAT_OBJECTIVE = 117,
    STAT_LOCKED = 119,
    STAT_SOUND_ON_USE = 130,
    STAT_PICKUP = 150,
    STAT_HIDDEN_PICKUP = 152,
    STAT_KEY = 160,
    STAT_SHARD = 300,
    STAT_SPRITE_SWITCH = 301,
    STAT_PROP = 302,
    STAT_BOSS = 305,
    STAT_EFFECT = 310,
};

/* lotags of STAT_EFFECTOR sprites */
enum {
    EFFECTOR_LIGHT_FLICKER = 4,
    EFFECTOR_LIGHT_SWITCHED = 12,
    EFFECTOR_DOOR_FIRST = 50,
    EFFECTOR_DOOR_SWINGING = 53,
    EFFECTOR_DOOR_SLIDING = 54,
};

/* picnums of STAT_RELAY sprites */
enum {
    RELAY_SECTOR = 2,
    RELAY_TIMER = 8,
};

#define CSTAT_BLOCKING   0x1
#define CSTAT_CENTRED    0x80
#define CSTAT_HITSCAN    0x100
#define CSTAT_TURNED     0x400
#define CSTAT_PALETTE    0x800
#define CSTAT_MODEL      0x1000
#define CSTAT_WALL_DECAL 0x4000
#define CSTAT_INVISIBLE  0x8000

#define CSTAT_SOLID         (CSTAT_BLOCKING | CSTAT_HITSCAN)
#define CSTAT_FACING_MASK   0x30
#define CSTAT_FACING_WALL   0x10
#define CSTAT_FACING_FLAT   0x20
#define CSTAT_FACING_SCREEN 0x30

/* sectors and walls */

#define WALLSTAT_MASKED      0x10
#define WALLSTAT_ONE_WAY     0x20
#define WALLSTAT_TRANSLUCENT 0x80
#define CEILINGSTAT_SKY      1
#define FLOORSTAT_SKY        1
#define CEILINGSTAT_SLOPED   2
#define FLOORSTAT_SLOPED     2

#define SECTOR_WATER_SURFACE 1
#define SECTOR_WATER         2
#define SECTOR_UNDERWATER    3

/* gSectorStaleHeights: the sector's floor and ceiling vertices need their heights rebuilt */
#define SECTOR_HEIGHTS_STALE 3

#define WALL_SWITCH 66
#define WALL_LOCKED 119

/* Build's CLIPMASK0 and CLIPMASK1 select wall cstat bits in the low half
   and sprite bits in the high half. CLIP_WALLS selects only the blocking wall bit. */
#define CLIPMASK_BLOCKING 0x00010001
#define CLIPMASK_HITSCAN  0x01000040

#define CLIP_WALLS      1
#define CLIP_MOVE_SHIFT 14
#define CLIP_HIT_KIND   0xC000
#define CLIP_HIT_WALL   0x8000
#define CLIP_HIT_SPRITE 0xC000
#define CLIP_HIT_INDEX  0x3FFF

/* actors */

#define ACTOR_NO_TRAIL     0x40
#define ACTOR_MUZZLE_LIGHT 0x100

/* a marine's SPRITE_STATE: tickProp's death code runs in states 1 to 3, and the death plays in 2 and 3. A use moves
   an idle one to the answer states, in which he turns and speaks */
#define ACTOR_STATE_IDLE         0
#define ACTOR_STATE_DEATH_START  1
#define ACTOR_STATE_DEATH_PLAYS  2
#define ACTOR_STATE_DEATH_ENDS   3
#define ACTOR_STATE_ANSWER_START 35
#define ACTOR_STATE_ANSWER_PLAYS 36

#define BODY_CHIMERA          0
#define BODY_ENFORCER         2
#define BODY_ENFORCER_CAPTAIN 3
#define BODY_BATTLE_ENFORCER  4
#define BODY_CYBORG_ENFORCER  5
#define BODY_PIG_COP          6
#define BODY_RIOT_PIG         7
#define BODY_PARAPSYCHE       8
#define BODY_ZOMBIE           9
#define BODY_BROODLING        11
#define BODY_SPORE_EGGS       16
#define BODY_BROODMOTHER      18
#define BODY_CAPITALIST_PIG   23
#define BODY_COWBOY_GRUNT     24
#define BODY_SAVAGE_GRUNT     25
#define BODY_SOLDIER_GRUNT    26
#define BODY_WAR_PIG          27
#define BODY_ROAD_HOG         28
#define BODY_BRAINSTORM       32
#define BODY_BOSS_ZERO        33
#define BODY_CUSTER           36
#define BODY_RIPPER           37
#define BODY_COWBOY_DUKE      38
#define BODY_APOCALYPSE_DUKE  39
#define BODY_POSH_DUKE        40
#define BODY_BATTLEDRESS_DUKE 41
#define BODY_EVIL_DUKE        42
#define BODY_XTERMINATOR      43

/* SKELETON_KIND: a human's aim bends its torso, and kinds 6 to 8 do not move by their root */
#define SKELETON_HUMAN                    0
#define SKELETON_PARAPSYCHE               1
#define SKELETON_BROODLING                4
#define SKELETON_BROOD_MOTHER             5
#define SKELETON_KINDS_WITHOUT_ROOT_FIRST 6
#define SKELETON_KINDS_WITHOUT_ROOT_LAST  8
#define SKELETON_ZOMBIE                   9
#define SKELETON_CHIMERA                  10
#define SKELETON_GIANT_HOG                11
#define SKELETON_CYBORG_SCORPION          12
#define SKELETON_BRAINSTORM               13
#define SKELETON_ZERO                     14
#define SKELETON_CYBORG_ENFORCER          15
#define CYBORG_ENFORCER_TORSO             1

#define ACTOR_ANIMATION_REQUESTED 0x8000

#define ANIMATION_SHOCKED 0x89

/* weapons and what they throw */

#define GAS_GRENADE_REACH 2048

/* a thrown pipebomb's SPRITE_EXTRA */
#define PIPEBOMB_BLOWS  1
#define PIPEBOMB_LANDED 2

/* the fire sound table's column for the sound that ends a looping fire sound, 0 when it does not loop */
#define FIRE_SOUND_END 1

#define AMMO_MAX 0 /* column in gWeaponAmmo */

/* effects and gibs */

enum {
    EFFECT_BULLET_PUFF = 6,
    EFFECT_POOL_RED = 11,
    EFFECT_TRAIL = 15,
    EFFECT_FIREBALL = 17,
    EFFECT_FLAME = 23,
    EFFECT_WALL_DRIP = 25,
    EFFECT_FIRE_DOME = 26,
    EFFECT_POOL_GREEN = 36,
    EFFECT_FLAME_TRAIL = 38,
    EFFECT_BLAST_SMALL = 39,
    EFFECT_BLAST = 41,
    EFFECT_BLOOD_PUFF = 42,
    EFFECT_BLAST_LARGE = 44,
    EFFECT_CHIP = 45,
    EFFECT_WRECKAGE = 55,
};

#define GIB_BLOOD_RED   1500
#define GIB_BLOOD_GREEN 1501
#define GIB_SPECIAL     1510
#define GIB_FIRE        5700
/* body 15's part, which no character has and which has no model */
#define GIB_LIMB        2094
#define PARTS_PER_BODY  4

#define ENFORCER_PARTS_FIRST        2038
#define PIG_PARTS_FIRST             2050
#define PIG_PARTS_LAST              2073
#define ZOMBIE_PARTS_FIRST          2082
#define ZOMBIE_PARTS_LAST           2085
#define BROOD_PARTS_FIRST           2090
#define BROOD_PARTS_LAST            2101
#define CYBORG_ENFORCER_PARTS_FIRST 2102
#define CYBORG_ENFORCER_PARTS_LAST  2105
#define CHIMERA_PARTS_FIRST         2106
#define BODY_PARTS_LAST             2109
#define MEAT_CHUNK_FIRST            2130
#define MEAT_CHUNK_LAST             2133
#define CACTUS_PARTS_FIRST          2414
#define CACTUS_PARTS_LAST           2416
#define CHIP_FINE                   1690
#define WRECKAGE_PARTS_FIRST        1713
#define WRECKAGE_PARTS_LAST         1716
#define PROP_DEBRIS_FIRST           1777
#define PROP_DEBRIS_LAST            1783
#define CHIPS_FIRST                 2384
#define CHIPS_LAST                  2392

/* items and pickups */

enum {
    ITEM_ARMOR,
    ITEM_SCUBA,
    ITEM_VITAMIN_X,
    ITEM_BOOTS,
    ITEM_MEDKIT,
    ITEM_NIGHT_VISION,
    ITEM_GAS_MASK,
    ITEM_COMPUTER,
};

/* inventory charge the game reads as the computer lid's angle */
#define COMPUTER_SHUT_CHARGE 0x1000
#define COMPUTER_OPEN_CHARGE 0x6000

/* SPRITE_XVEL of a pickup that has landed. The game drops one until it reads this */
#define PICKUP_LANDED (-1)

/* tiles and palettes */

/* a CI4 tile or model texture starts with its palette of RGBA16 colours */
#define TILE_PALETTE_COLOURS 16
#define TILE_PALETTE_BYTES   (TILE_PALETTE_COLOURS * 2)
/* a CI8 tile, which has no palette of its own and is drawn with the game's shared 256 colours */
#define TILE_SHARES_PALETTE  0x80

/* This tile stores 16 texels on each of its 13 rows despite a declared width of 23. */
#define TILE_WITH_CLIPPED_ROWS 14

#define PICANM_ANIMATION_MASK 0xC0

#define BLOOD_COLOUR_RED   20
#define BLOOD_COLOUR_GREEN 9
#define PALETTE_GAS_GREEN  22
#define PALETTE_GHOST      31
#define FLASH_PALETTE_NONE (-1)

#define TILE_SKY_RAMP 5946

#define TILE_CRAZED_GLASS 3261
#define TILE_MIRROR_GLASS 5300

#define TILE_CROSSHAIR_THREE_DOTS 3786
#define TILE_CROSSHAIR_DIAGONALS  3801
#define TILE_CROSSHAIR_TRIANGLES  3802
#define TILE_CROSSHAIR_RING       3803
#define TILE_CROSSHAIR_CROSS      5869
#define TILE_CROSSHAIR_DOT        5870
#define TILE_CROSSHAIR_TICKS      5871
#define TILE_CROSSHAIR_CORNER     5872
#define TILE_CROSSHAIR_BRACKETS   5873

#define TILE_ACTOR_FIRST         49
/* _spawn replaces each pair of wire sprites with a single decal. */
#define TILE_WIRE_FIRST          546
#define TILE_WIRE_LAST           549
#define TILE_WIRE_DECAL_FIRST    6083
#define TILE_EFFECT_MARKER       1247
#define TILE_SECURITY_CAMERA     1423
#define TILE_USE_SOUND_FIRST     1520
#define TILE_TRIPBOMB            1841
#define TILE_MAGNAVOLT           1844
#define TILE_KEY                 1957
#define TILE_KEY_ALT             1958
#define TILE_BARGE_FIRST         2310
#define TILE_BARGE_LAST          2314
#define TILE_BRAIN_PIECE         2341
#define TILE_LOCK                2361
#define TILE_THREE_KEY_LOCK      2484
#define TILE_KEYHOLE             3718
#define TILE_KEYHOLE_ALT         3719
#define TILE_SCREEN_CORNER       3836
#define TILE_TIME_LINK_ICON      3964
#define TILE_RADAR_DOT           5535
#define TILE_GAS_PUFF            5542
#define TILE_HEALTH_ICON         5692
#define TILE_POOL                5748
#define TILE_SCOPE               5868
#define TILE_CAMERA_REC          6069
#define TILE_MONITOR_CORNER      6070
#define TILE_CAMERA_LIGHT        6071

/* sounds */

#define SOUND_FULL_VOLUME 128
#define SOUND_PAN_CENTRED 128
/* The NTSC clock rounds the requested 22050 Hz to 22047 Hz. */
#define SOUND_GAME_HZ     22050
#define SOUND_DEVICE_HZ   22047
/* left and right, interleaved in every mix buffer */
#define SOUND_CHANNELS    2

#define SOUND_METAL_HIT     587
#define SOUND_STICK_HIT     588
#define SOUND_MENU_MOVE     746
#define SOUND_MENU_ACCEPT   747
#define SOUND_MENU_REFUSE   748
#define SOUND_ZOOM_OUT      873
#define SOUND_ZOOM_IN       1036
#define SOUND_COMPUTER_SHUT 1432
#define SOUND_COMPUTER_OPEN 1433

#define SOUND_DUKE_DONT_LIKE_IT             423
#define SOUND_DUKE_LETS_BOOGIE              438
#define SOUND_DUKE_WHOA_MAMA                911
#define SOUND_DUKE_WHO_WANTS_SOME           913
#define SOUND_DUKE_COME_GET_SOME            918
#define SOUND_DUKE_COOL                     919
#define SOUND_DUKE_GET_THE_LEAD_OUT         937
#define SOUND_DUKE_RIP_EM_A_NEW_ONE         940
#define SOUND_DUKE_BLOW_IT_OUT              942
#define SOUND_DUKE_SEE_YOU_IN_HELL          943
#define SOUND_DUKE_WHATS_THE_DIFFERENCE     944
#define SOUND_DUKE_WHAT_A_MESS              947
#define SOUND_DUKE_WHERE_IS_IT              949
#define SOUND_DUKE_HAIL_TO_THE_KING         951
#define SOUND_DUKE_GET_MEDIEVAL             952
#define SOUND_DUKE_UNF                      1008
#define SOUND_DUKE_SHOW_YOU_HOW             1164
#define SOUND_DUKE_WHAT_A_WASTE             1165
#define SOUND_DUKE_DAMN                     1166
#define SOUND_DUKE_HONOR_GUARD              1167
#define SOUND_DUKE_SHOOT_SOMETHING          1181
#define SOUND_DUKE_SMOKE_EM                 1501
#define SOUND_SOLDIER_REPORTING             1660
#define SOUND_SOLDIER_YES_SIR               1661
#define SOUND_SOLDIER_TOO_QUIET             1662
#define SOUND_SOLDIER_BUG_HUNT              1663
#define SOUND_SOLDIER_WHATEVER_YOU_SAY      1664
#define SOUND_SOLDIER_READY_TO_ROCK         1665
#define SOUND_DUKE_CHECK_MY_FIRE            1670

/* menus */

/* MenuItem flags */
#define MENU_HEADING 1
#define MENU_GREYED  2
#define MENU_SECTION 4

/* MenuItem behaviour */
#define MENU_SLIDES 1

/* align 1 centres the label on x */
#define MENU_TITLE_ITEM(label) { 1, GAME_CENTRED_X, 0, 0, label }

#define MENU_OBJECT_IMAGE_SHOWN 1

#define MENU_OBJECT_TRANSFORM_FLOATS 9

/* single levels */

#define KEY_HITAG_UP_SHIP_CREEK  4321
#define KEY_HITAG_ALIEN_MOTHER_A 806
#define KEY_HITAG_ALIEN_MOTHER_B 818
#define KEY_HITAG_THE_RACK       837

#define CAMERA_HITAG_TIME_LINK_A   400
#define CAMERA_HITAG_BASE_OPENING  401
#define CAMERA_HITAG_TIME_LINK_B   402
#define CAMERA_HITAG_ZERO_DEATH    925
#define CAMERA_HITAG_WHITECHAPEL_A 4010
#define CAMERA_HITAG_WHITECHAPEL_B 4070

/* the Brainstorm boss has no health of its own, each piece left standing counts for this much */
#define BRAIN_PIECE_HEALTH 25

#endif
