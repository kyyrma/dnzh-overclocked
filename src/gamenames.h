#ifndef GAMENAMES_H
#define GAMENAMES_H

/* aliases for game symbols the decompilation has not named */

#include "common.h"
#include "code0/code0.h"
#include "code0/main.h"
#include "code0/debug.h"
#include "code0/FDE0.h"
#include "code0/data/D8D20.h"
#include "code0/data/E0640.h"
#include "code1/code1.h"
#include "static/11B300.h"
#include "gamedefs.h"

typedef _D8D20UnkStruct2 Anim;
typedef _11B300UnkStruct2 BodyGibs;
typedef code0UnkStruct2 Inventory;
typedef _FDE0UnkStruct1 Joint;
typedef code1UnkStruct2 LevelRecord;
typedef _D8D20UnkStruct1 LimbKey;
typedef code1UnkStruct6 Menu;
typedef code1UnkStruct5 MenuItem;
typedef code0UnkStruct16 MenuObject;
typedef code0UnkStruct18 ModelVertex;
typedef code0UnkStruct17 PlayerView;
typedef code0unkStruct8 Pose;
typedef _D8D20UnkStruct3 RootKey;
typedef _E0640UnkStruct ScreenImage;
typedef _FDE0UnkStruct2 Skeleton;
typedef code0UnkStruct5 SpriteExt;

#define gActorPose              D_80197E40
#define gAirMeterAlpha          D_8012FD70
#define gAnimAimBlaster         D_800D818C
#define gAnimAimOneHanded       D_800D8678
#define gAnimAimPair            D_800D9830
#define gAnimAimPeacekeeper     D_800D869C
#define gAnimBackpedal          D_800D82AC
#define gAnimBrainstorm         D_800D9A94
#define gAnimBroodMother        D_800D97A0
#define gAnimBroodling          D_800D8480
#define gAnimChimera            D_800D8654
#define gAnimClimb              D_800D84A4
#define gAnimCrouch             D_800D8E10
#define gAnimCyborgEnforcer     D_800D884C
#define gAnimCyborgScorpion     D_800D8F54
#define gAnimDive               D_800D8414
#define gAnimDiveBare           D_800D8144
#define gAnimFall               D_800D860C
#define gAnimGiantHog           D_800D8DEC
#define gAnimJumpRunning        D_800D8558
#define gAnimJumpStanding       D_800D81F8
#define gAnimKnockedDown        D_800D8C84
#define gAnimLand               D_800D857C
#define gAnimLever              D_800D8630
#define gAnimLeverStrafeLeft    D_800D9098
#define gAnimLeverStrafeRight   D_800D90BC
#define gAnimParapsyche         D_800D8120
#define gAnimPlace              D_800D9344
#define gAnimPump               D_800D84C8
#define gAnimPumpStrafeLeft     D_800D9050
#define gAnimPumpStrafeRight    D_800D9074
#define gAnimReach              D_800D9638
#define gAnimRunAimOneHanded    D_800D89D8
#define gAnimRunAimPair         D_800D81B0
#define gAnimRunBare            D_800D821C
#define gAnimRunLong            D_800D89FC
#define gAnimRunOneHanded       D_800D8240
#define gAnimRunPair            D_800D8264
/* the animations a level script plays as 0x98 and 0x14 */
#define gAnimSceneCrawl         D_800D992C
#define gAnimSceneWalk          D_800D845C
#define gAnimSidestepLeft       D_800D83CC
#define gAnimSidestepLeftBare   D_800D833C
#define gAnimSidestepLeftPair   D_800D8384
#define gAnimSidestepRight      D_800D83F0
#define gAnimSidestepRightBare  D_800D8360
#define gAnimSidestepRightPair  D_800D83A8
#define gAnimStandBare          D_800D82D0
#define gAnimStandLong          D_800D81D4
#define gAnimStandOneHanded     D_800D82F4
#define gAnimStandPair          D_800D8318
#define gAnimSurface            D_800D95F0
#define gAnimSwim               D_800D87E0
#define gAnimSwimBare           D_800D85C4
#define gAnimSwimKick           D_800D99E0
#define gAnimSwimKickBare       D_800D99BC
#define gAnimThrow              D_800D8534
#define gAnimZero               D_800D8CF0
#define gAnimZombie             D_800D84EC
#define gAutoaimChoices         D_801CA670
/* the table gpBodyGibPicnums points at */
#define gBodyGibPicnums         D_0102464C
#define gCameraTargetSprite     D_800DEF1C
#define gChapterPicture         D_800E0454
#define gCharacterSelect        D_80106D30
#define gCharacterSelectPending D_8010554C
#define gCharacterList          D_01025BA0
#define gCharacterSkins         D_8012F6E4
#define gClearScreen            D_800BD3E8
#define gComputerScreenModel    D_800D42C0
#define gCourseBestSeconds      D_800E1930
#define gCourseFinishTick       D_800E192C
#define gCrosshairChoices       D_801CA60C
#define gCrosshairTiles         D_800E1964
#define gCurrentMenu            D_801CE5A8
#define gDamagePercent          D_0102578C
#define gDifficultyVoice        D_801CDA90
#define gDrawMuzzleFlash        D_80119A38
#define gDrawSpriteNum          D_801AE8F4
#define gDrawWorld              D_801A1970
#define gDrawnMenuObject        D_8012FD8C
#define gEdlBlocks              D_800E0D18
#define gEffectSpriteCount      D_801AC9F4
#define gEnvMapOn               D_8010A9AC
#define gFirePressed            D_800DEED0
#define gFireSounds             D_800DF680
#define gFireTable              D_800DF740
#define gFragCountChoices       D_801CAD88
#define gGameState              D_800BD3F9
#define gGameTicks              D_8012FD88
#define gGameType               D_801AD470
#define gGlobalViewRoll         D_801AC8E0
#define gHitscanDamage          D_01025968
#define gHudMessages            D_8012FCB0
#define gHudModelLights         D_800E18D0
#define gHudOrthoProjection     D_8012BC28
#define gHudShakeX              D_80119A94
#define gHudShakeY              D_80199944
#define gInPauseMenu            D_801AE914 /* Also set while the death menu is open. */
#define gInventory              D_8010A940
#define gItemMaxCharge          D_800E17E0
#define gItemModels             D_800D69C8
#define gItemModelsVictorian    D_800D69E8
#define gItemModelsWestern      D_800D6A08
#define gJumpStarted            D_801A6AD4
#define gJumpWindup             D_8012F914
#define gKingPlayer             D_800FE9D0
#define gLevelExitCountdown     D_800E1748
#define gLevelPictures          D_800E047C
#define gLevelRestarted         D_800DF585
#define gLevelStats             D_801A1958
#define gMapLoadRequest         D_800DEDE0
#define gMapNameTimer           D_8016A140
#define gMapNameTypedChars      D_8019994C
#define gMapStartDelay          D_800BD3F0
#define gMaskWallOpaque         D_801385F0
#define gMenuCheats             D_801CB48C
#define gMenuControllerConfig   D_801CAA1C
#define gMenuDepth              D_801CD980
#define gMenuDifficulty         D_801CB0BC
#define gMenuMain               D_801CB528
#define gMenuObjects            D_801A6D90
#define gMenuPad                D_801CDACC
#define gMenuPadCount           D_801CC8CA
#define gMenuPauseMultiplayer   D_801CB8F0
#define gMenuPauseOptions       D_801CB634
#define gMenuQuitGame           D_801CB698
#define gMenuRow                D_801CE5A0
#define gMenuState              D_801CDC64
#define gMenuTicks              D_801CC910
#define gMenuTransition         D_801CC8C0
#define gMenuTurn               D_801CA144
#define gMessageTimer           D_80138858
#define gMissionTimerStart      D_80138678
#define gModelMatrixCount       D_801A6D80
#define gModelTintAlpha         D_8012FD86
#define gModelTintMode          D_801A2688
#define gModelTranslucentMode   D_8019956C
#define gMoveDirection          D_80119A30
#define gMuzzleX                D_801AE910
#define gMuzzleY                D_8013F950
#define gMuzzleZ                D_8016A144
#define gObjectiveState         D_801AE91E
#define gOffOnChoices           D_801CA7A8
#define gPendingProcDelay       D_80119A5C
#define gPendingTeleport        D_800DF1A8
#define gPlayerAir              D_8011814A
#define gPlayerCamera           D_801A2790
#define gPlayerColour           D_8012DF04
#define gPlayerDefaultColour    D_800E1920
#define gPlayerFrags            D_800FF4F0
#define gPlayerReloading        D_8016A154
#define gPlayerShadowSprite     D_8012FCA0
#define gPlayerTeam             D_800E16A0
#define gPlayerWarpOffsetX      D_80138610
#define gPlayerWarpOffsetY      D_801AE480
#define gProgress               D_801CE5F0
#define gReplayingLevel         D_800FE3FC
#define gRestartLevel           D_801A1994
#define gRetraceCount           D_800FE9E0
#define gRightHandMatrix        D_801AFDE0
#define gSectorStaleHeights     D_800DF2F4
#define gShadeBlue              D_80138680
#define gShadeGreen             D_800FE410
#define gShadeRed               D_8016A148
/* the 256 RGBA16 colours every tile marked TILE_SHARES_PALETTE is drawn with */
#define gSharedPalette          D_01000008
#define gShotHasHit             D_80199638
#define gShotHitX               D_801AE918
#define gShotHitY               D_8010A9B0
#define gShotHitZ               D_8016A150
#define gShotHoldTicks          D_80199970
#define gSliderChoices          D_801CA970
#define gSoundChoices           D_801CA880
#define gSoundPlaces            D_800FEA98
#define gSplit2PChoices         D_801CA7F0
#define gSplit3PChoices         D_801CA838
#define gSpriteExt              D_8013B2D0
#define gSpritesInUse           D_801A2624
#define gTerminalFade           D_80106D40
#define gTimeLimitChoices       D_801CAE78
#define gViewProjection         D_8012B948
#define gWeaponAimCone          D_8013F920
#define gWeaponAmmo             D_800DF1D0
#define gWeaponBusy             D_800FE9D8
#define gWeaponCrosshairTiles   D_800E1934
/* the marker the game is walking the player to, -1 while the player has control */
#define gWalkToSprite           D_800DEE80
#define gWeaponFlashModels      D_800D689C
#define gWeaponFlashPalette     D_800D6964
#define gWeaponIconModels       D_800D683C
#define gWeaponModels           D_800D6784
#define gWeaponPickupPicnum     D_800DEDE4
#define gWeaponState            D_8011A680
#define gpBodyGibPicnums        D_801C0D70
#define gpHeadshotCharacters    D_800DF090

#define activateTag            func_8006B590
#define beginAlphaPalette      func_800124EC
#define beginFrame             func_80001AF8
#define beginGameText          func_8007F540
#define approxDistance2d       func_80040D40
#define approxDistance3d       func_80040D94
#define breakWall              func_8004CB3C
#define canUseWeapon           func_80079DE8
#define clearMenuObjects       func_8007F050
#define continueGame           func_801C392C
#define continueWithoutSaving  func_801C39C4
#define countPlayerProjectiles func_80079D38
#define damageActor            func_800494DC
#define deleteActor            func_8004BD24
#define detonatePipebombs      func_8006CD38
#define drawFrame              func_80000F00
#define drawHudIcon            func_8001D238
#define drawHudTile            func_800A34CC
#define drawLimb               func_8001270C
#define drawMenuObjectText     func_8008036C
#define drawParticles          func_8001DE9C
#define drawScanline           func_800A0D08
#define drawScreenImage        func_8007F7E8
#define drawScreenTile         func_800A359C
#define drawSpinningPlayer     func_800A0698
#define drawSpriteModel        func_8000F474
#define dropActorWeapon        func_80056600
#define emptyCache             cache1d_8002AAC0
#define endAlphaPalette        func_80012630
#define endGameText            func_8007F71C
#define findAimTarget          func_8004CE58
#define fireWeapon             func_8006D3B8
#define gameStringWidth        func_800800D8
#define getScreenFlashAlpha    func_8000EBD4
#define getSkeleton            func_80014040
#define getWaterLevel          func_80036490
#define gibActor               func_80058E44
#define healPlayer             func_80036520
#define hudToViewport          func_8001D128
#define lerpAngle              func_80040DFC
#define loadAnim               func_80016F7C
#define loadTileTexture        func_8000C3E4
#define openLevelSelect        func_801C7574
#define openMatchLevelSelect   func_801C8650
#define playPlayerLine         audio_80008574
#define playSfxAtSprite        audio_800077F4
#define poseActorAttachments   func_80015DE0
#define queueProc              main_80000624
#define quitGame               func_801C3874
#define replaySavedGame        func_801C399C
#define resetNewGame           func_801C37B8
#define resetPlayerInventory   func_80095390
#define setDifficultyDamage    func_80050408
#define setFogTint             func_80028F04
#define setGlobalView          func_8003DACC
#define setMenuRow             func_801C3A88
#define setModelDrawMode       func_8000F1E0
#define setOffBlast            func_8004BFDC
#define setPaletteShade        func_8000DBDC
#define setScreenFlash         func_8000EB4C
#define setTint                func_80029130
#define setTintAlpha           func_80029238
#define showMessage            func_800A419C
#define spawnEffect            func_8008E3E0
#define spawnEffectAhead       func_80045400
#define spawnGibs              func_80057540
#define spawnSprite            func_80058934
#define spriteIsInWater        func_8004EFB4
#define startDemoRecording     func_801C9E7C
#define startFadeOut           func_8008E01C
#define startMap               main_80001F40
#define startNextDemo          func_801C9B48
#define startUpperAnim         func_80017090
#define teleportActor          func_8004EA40
#define tickGame               func_800017AC
#define tickMenuObjects        func_8007EEC4
#define tickProp               func_800965F8
#define unblankVideo           main_80000610
#define updatePlayerView       func_8003F340
#define useInventoryItem       func_8009584C
#define useNearby              func_8006A0A0
#define wakeActorsAround       func_80056C00

/* accessors for unnamed struct fields */

/* Player */
#define PLAYER_FVEL(p)                 ((p)->unk20)
#define PLAYER_SVEL(p)                 ((p)->unk24)
#define PLAYER_LAST_X(p)               ((p)->unk28)
#define PLAYER_LAST_Y(p)               ((p)->unk2C)
#define PLAYER_LAST_Z(p)               ((p)->unk30)
#define PLAYER_LOOK_PITCH(p)           ((p)->unk3E)
#define PLAYER_EYE_HEIGHT(p)           ((p)->unk40)
#define PLAYER_JUMP_HELD(p)            ((p)->unk44)
#define PLAYER_DEATH_STATE(p)          ((p)->unk45)
#define PLAYER_SPAWN_HEALTH(p)         ((p)->unk46)
#define PLAYER_MAX_HEALTH(p)           ((p)->unk48)
#define PLAYER_SPRITE(p)               ((p)->unk4A)
#define PLAYER_IDLE_TICKS(p)           ((p)->unk4E)
#define PLAYER_RIDE_SPRITE(p)          ((p)->unk50)
#define PLAYER_CAMERA_SPRITE(p)        ((p)->unk52)
#define PLAYER_UNDERWATER(p)           ((p)->unk54)
#define PLAYER_VIEW_UNDERWATER(p)      ((p)->unk55)
#define PLAYER_AT_SURFACE(p)           ((p)->unk56)
#define PLAYER_ON_LADDER(p)            ((p)->unk58)
#define PLAYER_ON_FLOOR(p)             ((p)->unk59)
#define PLAYER_IN_VENT(p)              ((p)->unk5A)
#define PLAYER_IN_WATER(p)             ((p)->unk5B)
#define PLAYER_CART_DUCKING(p)         ((p)->unk5C)
#define PLAYER_THIRD_PERSON_SETTING(p) ((p)->unk61)
#define PLAYER_CAMERA_DISTANCE(p)      ((p)->unk64)
#define PLAYER_VIEW_SECTNUM(p)         ((p)->unk68)
#define PLAYER_CAMERA_ALPHA(p)         ((p)->unk6A)
#define PLAYER_SCOPE_MODE(p)           ((p)->unk6C)
#define PLAYER_ZOOM(p)                 ((p)->unk6E)
#define PLAYER_SPAWN_WEAPON(p)         ((p)->unk70)
#define PLAYER_KNOCKDOWN_TICKS(p)      ((p)->unk84)
#define PLAYER_TOILET_TICKS(p)         ((p)->unk86)

/* Actor */
#define ACTOR_HEALTH(p)       ((p)->unk8)
#define ACTOR_SCRIPT_VAR4(p)  ((p)->unk54)
#define ACTOR_SCRIPT_VAR6(p)  ((p)->unk5C)
#define ACTOR_SCRIPT_VAR7(p)  ((p)->unk60)
#define ACTOR_HIDDEN_LIMBS(p) ((p)->unk68)
#define ACTOR_AIM_PITCH(p)    ((p)->unk7C)
#define ACTOR_ARMOR(p)        ((p)->unk7E)
#define ACTOR_TYPE(p)         ((p)->unk84)
/* the animation's id, with ACTOR_ANIMATION_REQUESTED set while a new one waits to start */
#define ACTOR_ANIMATION(p)    ((p)->unk86)
#define ACTOR_ANIMATION_ID(p) (ACTOR_ANIMATION(p) & (ACTOR_ANIMATION_REQUESTED - 1))
/* 100 less a bullet hit's height in percent of the model, 0xFF after other hits */
#define ACTOR_HIT_HEIGHT(p)   ((p)->unk98)
#define ACTOR_WEAPON(p)       ((p)->unk99)
#define ACTOR_DAMAGE_TYPE(p)  ((p)->unk9E)

/* SpriteType */
#define SPRITE_OWNER(p) ((p)->unk16)
#define SPRITE_XVEL(p)  ((p)->unk18)
#define SPRITE_YVEL(p)  ((p)->unk1A)
#define SPRITE_ZVEL(p)  ((p)->unk1C)
#define SPRITE_EXTRA(p) ((p)->unk22)
#define SPRITE_SHADE(p) ((p)->unk24)
#define SPRITE_PAL(p)   ((p)->unk25)
#define SPRITE_STATE(p) ((p)->unk2B)
/* on a damage source, the player who fired it */
#define SPRITE_FIRING_PLAYER(p) ((p)->unk2A)
/* on flying wreckage, the angle it turns by each tick */
#define WRECKAGE_SPIN(p) ((p)->unk2A)

/* a gib's Actor: what the game turns it by each tick */
#define GIB_PITCH_SPIN(p) ACTOR_SCRIPT_VAR6(p)
#define GIB_ROLL_SPIN(p)  ACTOR_SCRIPT_VAR7(p)

/* SectorType */
#define SECTOR_LOTAG(p) ((p)->unk18)

/* WallType */
#define WALL_LOTAG(p) ((p)->unk14)
/* the colour a wall end is lit with */
#define WALL_RED(p)   ((p)->unk1D)
#define WALL_GREEN(p) ((p)->unk1E)
#define WALL_BLUE(p)  ((p)->unk1F)

/* ModelInfo */
#define MODEL_DSIZE(p) ((p)->unk8)

/* _11B300UnkStruct1 */
#define SKIN_WEAPON(p) ((p)->unk8)
#define SKIN_SPEED_PERCENT(p) ((p)->unkA)

/* BodyGibs */
#define BODY_TYPES           ARRAY_COUNT(gBodyGibPicnums)
#define BODY_GIBS_PICNUM1(p) ((p)->unk0)
#define BODY_GIBS_PICNUM2(p) ((p)->unk2)
#define BODY_GIBS_PICNUM3(p) ((p)->unk4)
#define BODY_GIBS_PICNUM4(p) ((p)->unk6)

/* LimbKey */
#define LIMB_KEY_YAW(p)   ((p)->unk0)
#define LIMB_KEY_PITCH(p) ((p)->unk2)
#define LIMB_KEY_ROLL(p)  ((p)->unk4)

/* Anim */
#define ANIM_FRAME_COUNT(p) ((p)->unk14)
#define ANIM_ROOT_KEYS(p)   ((p)->unk18)
#define ANIM_LIMB_KEYS(p)   ((p)->unk1C)
#define ANIM_FLAGS(p)       ((p)->unk20)

/* RootKey */
#define ROOT_KEY_X(p) ((p)->unk0)
#define ROOT_KEY_Z(p) ((p)->unk2)
#define ROOT_KEY_Y(p) ((p)->unk4)

/* Joint */
#define JOINT_X(p)      ((p)->unk0)
#define JOINT_Z(p)      ((p)->unk4)
#define JOINT_Y(p)      ((p)->unk8)
#define JOINT_PARENT(p) ((p)->unk18)

/* Skeleton */
#define SKELETON_KIND(p)        ((p)->unk0)
#define SKELETON_JOINT_COUNT(p) ((p)->unk2)
#define SKELETON_JOINTS(p)      ((p)->unk8)

/* MenuObject */
#define MENU_OBJECT_ACTIVE(p)       ((p)->unk0)
#define MENU_OBJECT_TYPE(p)         ((p)->unk8)
#define MENU_OBJECT_IMAGE_FLAGS(p)  ((p)->unkC)
#define MENU_OBJECT_IMAGE_ALPHA(p)  ((p)->unk10)
#define MENU_OBJECT_TEXT_FLAGS(p)   ((p)->unkC)
#define MENU_OBJECT_TEXT_ALPHA(p)   ((p)->unk10)
#define MENU_OBJECT_TEXT_SHADE(p)   ((p)->unk11)
#define MENU_OBJECT_ALPHA(p)        ((p)->unk12)
#define MENU_OBJECT_X(p)            ((p)->unk34)
#define MENU_OBJECT_Y(p)            ((p)->unk38)
#define MENU_OBJECT_DEPTH(p)        ((p)->unk3C)
#define MENU_OBJECT_SCALE(p)        ((p)->unk40)
#define MENU_OBJECT_COLOUR(p)       ((p)->unk6B)
#define MENU_OBJECT_IMAGE(p)        ((p)->unk70)
#define MENU_OBJECT_TEXT(p)         ((p)->unk70)
#define MENU_OBJECT_ALIGN(p)        ((p)->unk74)
#define MENU_OBJECT_FONT(p)         ((p)->unk78)
#define MENU_OBJECT_DISPLAY_LIST(p) ((p)->unkA4)
#define MENU_OBJECT_LIGHTS(p)       ((p)->unkAC)

/* where a MenuObject's placement starts, MENU_OBJECT_TRANSFORM_FLOATS floats with position and scale first */
#define MENU_OBJECT_TRANSFORM_OFFSET offsetof(MenuObject, unk34)

/* PlayerView */
#define VIEW_ANG(p)          ((p)->unk16)
#define VIEW_PITCH(p)        ((p)->unk18)
#define VIEW_ROLL(p)         ((p)->unk1A)
#define VIEW_ANG_OFFSET(p)   ((p)->unk1C)
#define VIEW_PITCH_OFFSET(p) ((p)->unk1E)

/* Inventory */
#define INVENTORY_SELECTED(p) ((p)->unk0)
#define INVENTORY_ACTIVE(p)   ((p)->unk2)
#define INVENTORY_CHARGE(p)   ((p)->unkA)

/* code0UnkStruct22 */
#define FRAGS_POINTS(p)    ((p)->unk0)
#define FRAGS_PENALTIES(p) ((p)->unk2)

/* code0UnkStruct4 */
#define LEVEL_STATS_TIME(p)   ((p)->unkC)
#define LEVEL_STATS_RATING(p) ((p)->unk10)

/* code1UnkStruct3, the progress the Controller Pak held */
#define PROGRESS_LEVELS(p)     ((p)->unk4)
#define PROGRESS_REACHED(p)    ((p)->unkFD5)
#define PROGRESS_WETWORLD(p)   ((p)->unkFD6)
#define PROGRESS_GOING_DOWN(p) ((p)->unkFD7)

/* code1UnkStruct2, the record of a finished level and the equipment it ended with */
#define LEVEL_RECORD_HEALTH(p)  ((p)->unk0)
#define LEVEL_RECORD_WEAPON(p)  ((p)->unk2)
#define LEVEL_RECORD_WEAPONS(p) ((p)->unk4)
#define LEVEL_RECORD_ITEMS(p)   ((p)->unk148)
#define LEVEL_RECORD_TIME(p)    ((p)->unk172)
#define LEVEL_RECORD_RATING(p)  ((p)->unk182)

/* SpriteExt */
#define SPRITE_EXT_PITCH(p) ((p)->unk0)
#define SPRITE_EXT_ROLL(p)  ((p)->unk2)
#define SPRITE_EXT_YAW(p)   ((p)->unk4)
#define SPRITE_EXT_FADE(p)  ((p)->unk6)

/* audioUnkStruct1, a playing sound's slot */
#define SOUND_PLACE_SFX(p)   ((p)->unk4)
#define SOUND_PLACE_TICKS(p) ((p)->unk6)

/* Pose */
#define POSE_UPPER_FRAME(p)        ((p)->unk0)
#define POSE_LOWER_FRAME(p)        ((p)->unk2)
#define POSE_UPPER_ANIM(p)         ((p)->unk4)
#define POSE_LOWER_ANIM(p)         ((p)->unk8)
#define POSE_UPPER_FADE_LEFT(p)    ((p)->unkC)
#define POSE_LOWER_FADE_LEFT(p)    ((p)->unkE)
#define POSE_UPPER_FADE_LENGTH(p)  ((p)->unk10)
#define POSE_LOWER_FADE_LENGTH(p)  ((p)->unk12)
#define POSE_UPPER_FADING_FRAME(p) ((p)->unk14)
#define POSE_LOWER_FADING_FRAME(p) ((p)->unk16)
#define POSE_UPPER_FADING_ANIM(p)  ((p)->unk18)
#define POSE_LOWER_FADING_ANIM(p)  ((p)->unk1C)

/* code1UnkStruct4 */
#define MENU_STATE_MULTIPLAYER(p) ((p)->unk0)
#define MENU_STATE_PLAYERS(p)     ((p)->unk1)
#define MENU_STATE_GAME_TYPE(p)   ((p)->unk2)

/* MenuItem */
#define MENU_ITEM_FLAGS(p)     ((p)->unk4)
#define MENU_ITEM_BEHAVIOUR(p) ((p)->unk6)
#define MENU_ITEM_LABEL(p)     ((p)->unk8)
#define MENU_ITEM_PROC(p)      ((p)->unkC)
#define MENU_ITEM_SUBMENU(p)   ((p)->unk10)
#define MENU_ITEM_CHOICES(p)   ((p)->unk14)
#define MENU_ITEM_VALUE(p)     ((p)->unk18)

/* Menu */
#define MENU_COUNT(p)  ((p)->unk0)
#define MENU_ROWS(p)   ((p)->unk4)
#define MENU_CURSOR(p) ((p)->unkC)

/* Config */
#define MENU_INDEX_PAUSE(c)       ((c)->menuIndex.unkA)
#define MENU_INDEX_RESTART(c)     ((c)->menuIndex.unkC)
#define MENU_INDEX_DEATH(c)       ((c)->menuIndex.unkF)
#define MENU_INDEX_TALLY(c)       ((c)->menuIndex.unk11)
#define CONFIG_CHEATS_UNLOCKED(c) ((c)->unk50)

#endif
