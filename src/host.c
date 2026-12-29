#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#endif
#include <SDL.h>
#include "common.h"
#include "port.h"
#include "oc_version.h"
#include "assets.h"
#include "audio/playback.h"
#include "controller/controller_sdl.h"
#include "demo.h"
#include "devtool.h"
#include "display.h"
#include "export.h"
#include "fast3d/gfx_opengl.h"
#include "fast3d/gfx_sdl.h"
#include "file.h"
#include "gamenames.h"
#include "hud.h"
#include "imagefile.h"
#include "input.h"
#include "loop.h"
#include "debugmenu.h"
#include "mist.h"
#include "packs.h"
#include "profile.h"
#include "rom.h"
#include "savegame.h"
#include "setup/setup.h"
#include "snapshot.h"
#include "subtitles.h"
#include "textures.h"

void mainLoop(void *arg);

/* Raw save images contain pointers into this arena. Its bytes are captured
   separately from game data and BSS. */
_Alignas(64) static u8 sCache[CACHE_ARENA_SIZE];
static bool sSaveSettings;
static bool sVideo;
static double sTimedFrameSeconds;

#ifdef _WIN32
static void attach_terminal(void)
{
    /* A GUI process has no console of its own. Keep inherited files and pipes. */
    if (AttachConsole(ATTACH_PARENT_PROCESS))
    {
        if (_fileno(stdout) < 0)
            freopen("CONOUT$", "w", stdout);
        if (_fileno(stderr) < 0)
            freopen("CONOUT$", "w", stderr);
    }
}

static void startup_error(const char *message)
{
    if (_fileno(stderr) < 0 && !devtool_is_headless())
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Overclocked", message, NULL);
}

/* The graphics backends call exit() on initialization failure. */
static void check_video_startup(void)
{
    if (!sVideo)
        startup_error("Could not start the game window. Check that your graphics driver supports OpenGL 3.0.");
}
#endif

void port_quit(void)
{
    exit(devtool_exit_status());
}

void port_apply_frame_rate(void)
{
    bool interactive = !devtool_is_headless();
    bool sync = interactive && configVsync;
    bool changed = gfx_sdl.set_swap_interval(sync);
    uint32_t limit = 0;

    if (interactive && configFrameLimit == FRAME_LIMIT_CUSTOM)
        limit = configFrameRate;
    if (interactive && configFrameLimit == FRAME_LIMIT_AUTO && !(sync && changed))
        gfx_sdl.get_active_window_refresh_rate(&limit);
    gfx_set_target_fps(limit);
    sTimedFrameSeconds = limit ? 1.0 / limit : 0.0;
}

void port_apply_texture_filter(void)
{
    gfx_opengl_api.set_texture_filter(configTextureFilter ? FILTER_LINEAR : FILTER_NONE);
}

static void fullscreen_changed(bool enabled)
{
    configFullscreen = enabled;
    display_apply();
}

/* Register before the demo hooks so their settings are unwound first. */
static void finish(void)
{
    if (sSaveSettings)
        configfile_save();
    rom_free();
    if (sVideo)
    {
        debugmenu_shutdown();
        gfx_destroy();
    }
    SDL_Quit();
}

static void run(void)
{
    /* Run the blank controller checks without waiting. Demos still need those ticks. */
    if (configSkipIntro && (gStartMap < 0) && !devtool_is_headless())
    {
        input_poll_pads();
        for (int i = 0; i < 3 * TICKS_PER_SECOND; i++)
        {
            if ((gGameState != GAME_STATE_CHECK_CONTROLLERS) && (gGameState != GAME_STATE_TRANSITION))
                break;
            loop_frame(1.0 / TICKS_PER_SECOND);
        }
    }

    double previous = gfx_sdl.get_time();
    double previewStart = 0.0;
    for (;;)
    {
        gfx_picture_aspect = gGameState == GAME_STATE_LOGOS ? ORIGINAL_ASPECT : display_aspect_ratio();
        gfx_crisp_rectangles = !configModernHud;
        gfx_gamma = (float)configGamma / GAMMA_NEUTRAL;
        gfx_crt = configCrtFilter;
        profile_phase(PROFILE_EVENTS);
        gfx_start_frame(MAX((int)configAntialiasing, 1));
        input_poll_pads();

        input_update_holds(false);
        hud_frame();
        double now = gfx_sdl.get_time();
        /* A thumbnail can use part of the next frame's wait. Sample at the
           swap for that frame, or the view advances too far and then too
           little. Keep the normal clock for late frames and catch-up ticks. */
        if (previewStart && (now - previewStart < sTimedFrameSeconds) && (now - previous <= 1.0 / TICKS_PER_SECOND))
            now = previewStart;
        double elapsed = now - previous;
        previous = now;
        int frames = demo_count_frames_due(elapsed);
        for (int i = 0; i < frames; ++i)
            loop_frame(demo_next_frame_seconds(elapsed));

        profile_phase(PROFILE_DRAW);
        loop_draw();
        profile_phase(PROFILE_RENDER);
        gfx_current_native_viewport.width = gScreenWidth;
        gfx_current_native_viewport.height = gScreenHeight;
        bool preview = (sTimedFrameSeconds > 0.0) && savegame_is_capturing();
        gfx_run(gDisplayList[gGfxTaskIndex]);
        previewStart = preview ? gfx_sdl.get_time() : 0.0;
        savegame_finish_preview();

        profile_phase(PROFILE_AUDIO);
        playback_frame();
        profile_phase(PROFILE_PRESENT);
        profile_frame();
    }
}

static SDL_Thread *sAssets;
static int sAssetStatus;

static int SDLCALL unpack_rom(void *unused)
{
    if (!load_assets())
        return EXIT_FAILURE;
    packs_scan_models();
    file_release_listing();
    return EXIT_SUCCESS;
}

/* Graphics setup may exit early. Join before any shutdown code can free the ROM. */
static void join_assets(void)
{
    if (sAssets)
    {
        SDL_WaitThread(sAssets, &sAssetStatus);
        sAssets = NULL;
    }
    packs_wait_pictures();
}

static bool load_game_files(void)
{
    if (!sAssets)
    {
        packs_start_pictures();
        sAssetStatus = unpack_rom(NULL);
    }
    join_assets();
    if (sAssetStatus != EXIT_SUCCESS)
    {
        fprintf(stderr, "Could not initialize game assets.\n");
        return false;
    }
    subtitles_load();
    packs_load();
    file_release_listing();
    rom_free();
    return true;
}

#ifdef __linux__
static void set_window_icon(void)
{
    s32 width, height;
    u8 *pixels = imagefile_load("data/icon.webp", &width, &height);
    SDL_Surface *icon;

    if (pixels == NULL)
        return;
    icon = SDL_CreateRGBSurfaceWithFormatFrom(pixels, width, height, 32, width * IMAGE_RGBA32_BYTES,
                                              SDL_PIXELFORMAT_RGBA32);
    SDL_SetWindowIcon(SDL_GL_GetCurrentWindow(), icon);
    SDL_FreeSurface(icon);
    free(pixels);
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    attach_terminal();
#endif
    if (devtool_show_help(argc, argv))
        return EXIT_SUCCESS;
    snapshot_disable_aslr(argv);
    SDL_SetMainReady();
    char *base = SDL_GetBasePath();
    bool ready = base && file_use_game_folder(base);
    SDL_free(base);
    if (!ready)
    {
        fprintf(stderr, "Cannot select the application directory.\n");
#ifdef _WIN32
        startup_error("Could not open the game folder. Check that you have permission to access it.");
#endif
        return EXIT_FAILURE;
    }
    atexit(finish);
    export_run_if_asked(argc, argv);
    devtool_parse_args(argc, argv);
    if (devtool_is_headless())
    {
        if (!rom_find())
        {
            puts(ROM_MISSING_TEXT);
            return EXIT_FAILURE;
        }
    }
    else if (!setup_prepare(argc, argv))
        return EXIT_FAILURE;
    configfile_load();
    devtool_assign_keyboard();
    demo_init();

#ifdef _WIN32
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        fprintf(stderr, "Could not initialize SDL video: %s\n", SDL_GetError());
#ifdef _WIN32
        char message[512];
        SDL_snprintf(message, sizeof(message), "Could not start the display.\n\n%s", SDL_GetError());
        startup_error(message);
#endif
        return EXIT_FAILURE;
    }
    bool setup = setup_active();
    /* A configured desktop install can unpack the ROM and prepare its models
       during context creation. Setup must finish installing packs first. */
    if (!setup && (SDL_GetCPUCount() > 1) && (atexit(join_assets) == 0))
    {
        packs_discover();
        sAssets = SDL_CreateThread(unpack_rom, "assets", NULL);
    }

#ifdef _WIN32
    atexit(check_video_startup);
#endif
    gfx_init(&gfx_sdl, &gfx_opengl_api, "Duke Nukem: Zero Hour Overclocked " OC_VERSION, false,
             1280, 720, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#ifdef __linux__
    set_window_icon();
#endif
    /* The renderer's texture limit is now available to picture probes. */
    if (sAssets)
        packs_start_pictures();
    debugmenu_init();
    sVideo = true;
    if (setup)
    {
        int result = setup_run(load_game_files);
        if (result <= 0)
            return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (!devtool_is_headless())
    {
        display_apply();
#ifdef _WIN32
        gfx_show_game_window();
#endif
    }
    gfx_sdl.set_fullscreen_changed_callback(fullscreen_changed);
    port_apply_frame_rate();
    port_apply_texture_filter();
    if (!setup && !load_game_files())
    {
#ifdef _WIN32
        startup_error("Could not load game data. Run Overclocked with -setup and select your US ROM.");
#endif
        return EXIT_FAILURE;
    }

    gCacheMemStart = sCache;
    gCacheMemEnd = sCache + sizeof(sCache);
    textures_init();
    atexit(pads_close);
    mainLoop(NULL);
    mist_init();
    playback_start();
    atexit(playback_stop);
    sSaveSettings = !devtool_is_headless();
    run();
    return EXIT_SUCCESS;
}
