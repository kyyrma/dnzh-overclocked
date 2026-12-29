#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include <time.h>

#include "gfx_sdl.h"
#include "../setup/setup.h"
#include "../mouse.h"
#include "../window.h"
#include "../debugmenu.h"
#include "../input.h"
#include "../demo.h"
#include "../devtool.h"
#include "../loop.h"
extern "C" {
#include <PR/gbi.h>
#include "gfx_api.h"
#include "../port.h"
#include "../configfile.h"
}

// define a way to yield the cpu when in a busy wait
#ifdef _WIN32
#include "gl_api.h"
// winapi provides a yield macro
#include <windows.h>
#include <SDL_syswm.h>
#define DO_YIELD() YieldProcessor()
#elif defined(__linux__) && defined(SDL_CPUPauseInstruction)
#define DO_YIELD() SDL_CPUPauseInstruction()
#elif defined(__aarch64__) || defined(__arm__)
// same as YieldProcessor() on ARM Windows
#define DO_YIELD() __asm__ volatile("dmb ishst\n\tyield":::"memory")
#else
#define DO_YIELD() do { } while (0)
#endif

static SDL_Window* wnd;
static SDL_GLContext ctx;
static int inverted_scancode_table[SDL_NUM_SCANCODES];
static bool mouse_capture_wanted;
static bool mouse_captured;
static int mouse_dx, mouse_dy;

static void mouse_update_capture(void) {
    bool capture = mouse_capture_wanted && !debugmenu_is_open() && wnd != NULL && (SDL_GetWindowFlags(wnd) & SDL_WINDOW_INPUT_FOCUS);
    // Stop taking motion immediately, even if SDL fails to release the mouse.
    if (capture != (SDL_GetRelativeMouseMode() == SDL_TRUE) &&
        SDL_SetRelativeMouseMode(capture ? SDL_TRUE : SDL_FALSE) != 0) {
        capture = false;
    }
    if (capture != mouse_captured) {
        mouse_captured = capture;
        mouse_dx = mouse_dy = 0;
    }
}

void mouse_set_capture(bool capture) {
    mouse_capture_wanted = capture;
    mouse_update_capture();
}

// Rows of a fullscreen window that extend_past_monitor keeps above the screen. They are not part of the picture.
static int hidden_rows(void) {
#ifdef _WIN32
    SDL_Rect bounds;
    int width, height;

    if ((SDL_GetWindowFlags(wnd) & SDL_WINDOW_FULLSCREEN) &&
        SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(wnd), &bounds) == 0) {
        SDL_GetWindowSize(wnd, &width, &height);
        if (height > bounds.h) {
            return height - bounds.h;
        }
    }
#endif
    return 0;
}

bool mouse_position(float *x, float *y) {
    int px, py, width, height;

    if (wnd == NULL || mouse_captured || !(SDL_GetWindowFlags(wnd) & SDL_WINDOW_MOUSE_FOCUS)) {
        return false;
    }
    SDL_GetMouseState(&px, &py);
    SDL_GetWindowSize(wnd, &width, &height);
    const int hidden = hidden_rows();
    py -= hidden;
    height -= hidden;
    if (width <= 0 || height <= 0 || !gfx_current_game_window_viewport.width || !gfx_current_game_window_viewport.height) {
        return false;
    }
    px = px * (int)gfx_current_window_dimensions.width / width;
    py = py * (int)gfx_current_window_dimensions.height / height;
    *x = (float)(px - gfx_current_game_window_viewport.x) / gfx_current_game_window_viewport.width;
    *y = (float)(py - gfx_current_game_window_viewport.y) / gfx_current_game_window_viewport.height;
    return true;
}

static void mouse_apply_cursor(void) {
    // -1 so the first frame sets it, whatever the ROM picker left
    static int shown = -1;
    int show = debugmenu_is_open() ? SDL_ENABLE : SDL_DISABLE;

    if (show != shown) {
        SDL_ShowCursor(show);
        shown = show;
    }
}

void mouse_get_delta(int *dx, int *dy) {
    *dx = mouse_dx;
    *dy = mouse_dy;
    mouse_dx = mouse_dy = 0;
    demo_filter_mouse(dx, dy);
}

void mouse_peek_delta(int *dx, int *dy) {
    *dx = mouse_dx;
    *dy = mouse_dy;
}

static void mouse_motion(int dx, int dy) {
    mouse_dx = (int)SDL_clamp((Sint64)mouse_dx + dx, -SDL_MAX_SINT32, SDL_MAX_SINT32);
    mouse_dy = (int)SDL_clamp((Sint64)mouse_dy + dy, -SDL_MAX_SINT32, SDL_MAX_SINT32);
}

void gfx_apply_menu_open(void) {
    mouse_update_capture();
    input_set_blocked(debugmenu_is_open());
}

static void (*on_fullscreen_changed_callback)(bool is_now_fullscreen);

static int target_fps = 120; // above 60 since vsync is enabled by default
static uint64_t previous_time;
static uint32_t sync_refresh;
static uint64_t sync_sample;
static int sync_frames;
static uint64_t qpc_freq;
static int64_t spin_100ns = 15000;

// libultraship Fast3D key mapping. InputCode stores extended scan codes with bit 8 set.
const SDL_Scancode windows_scancode_table[] = {
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_ESCAPE,
    SDL_SCANCODE_1,
    SDL_SCANCODE_2,
    SDL_SCANCODE_3,
    SDL_SCANCODE_4,
    SDL_SCANCODE_5,
    SDL_SCANCODE_6, /* 0 */
    SDL_SCANCODE_7,
    SDL_SCANCODE_8,
    SDL_SCANCODE_9,
    SDL_SCANCODE_0,
    SDL_SCANCODE_MINUS,
    SDL_SCANCODE_EQUALS,
    SDL_SCANCODE_BACKSPACE,
    SDL_SCANCODE_TAB, /* 0 */

    SDL_SCANCODE_Q,
    SDL_SCANCODE_W,
    SDL_SCANCODE_E,
    SDL_SCANCODE_R,
    SDL_SCANCODE_T,
    SDL_SCANCODE_Y,
    SDL_SCANCODE_U,
    SDL_SCANCODE_I, /* 1 */
    SDL_SCANCODE_O,
    SDL_SCANCODE_P,
    SDL_SCANCODE_LEFTBRACKET,
    SDL_SCANCODE_RIGHTBRACKET,
    SDL_SCANCODE_RETURN,
    SDL_SCANCODE_LCTRL,
    SDL_SCANCODE_A,
    SDL_SCANCODE_S, /* 1 */

    SDL_SCANCODE_D,
    SDL_SCANCODE_F,
    SDL_SCANCODE_G,
    SDL_SCANCODE_H,
    SDL_SCANCODE_J,
    SDL_SCANCODE_K,
    SDL_SCANCODE_L,
    SDL_SCANCODE_SEMICOLON, /* 2 */
    SDL_SCANCODE_APOSTROPHE,
    SDL_SCANCODE_GRAVE,
    SDL_SCANCODE_LSHIFT,
    SDL_SCANCODE_BACKSLASH,
    SDL_SCANCODE_Z,
    SDL_SCANCODE_X,
    SDL_SCANCODE_C,
    SDL_SCANCODE_V, /* 2 */

    SDL_SCANCODE_B,
    SDL_SCANCODE_N,
    SDL_SCANCODE_M,
    SDL_SCANCODE_COMMA,
    SDL_SCANCODE_PERIOD,
    SDL_SCANCODE_SLASH,
    SDL_SCANCODE_RSHIFT,
    SDL_SCANCODE_PRINTSCREEN, /* 3 */
    SDL_SCANCODE_LALT,
    SDL_SCANCODE_SPACE,
    SDL_SCANCODE_CAPSLOCK,
    SDL_SCANCODE_F1,
    SDL_SCANCODE_F2,
    SDL_SCANCODE_F3,
    SDL_SCANCODE_F4,
    SDL_SCANCODE_F5, /* 3 */

    SDL_SCANCODE_F6,
    SDL_SCANCODE_F7,
    SDL_SCANCODE_F8,
    SDL_SCANCODE_F9,
    SDL_SCANCODE_F10,
    SDL_SCANCODE_NUMLOCKCLEAR,
    SDL_SCANCODE_SCROLLLOCK,
    SDL_SCANCODE_HOME, /* 4 */
    SDL_SCANCODE_UP,
    SDL_SCANCODE_PAGEUP,
    SDL_SCANCODE_KP_MINUS,
    SDL_SCANCODE_LEFT,
    SDL_SCANCODE_KP_5,
    SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_KP_PLUS,
    SDL_SCANCODE_END, /* 4 */

    SDL_SCANCODE_DOWN,
    SDL_SCANCODE_PAGEDOWN,
    SDL_SCANCODE_INSERT,
    SDL_SCANCODE_DELETE,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_NONUSBACKSLASH,
    SDL_SCANCODE_F11, /* 5 */
    SDL_SCANCODE_F12,
    SDL_SCANCODE_PAUSE,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_LGUI,
    SDL_SCANCODE_RGUI,
    SDL_SCANCODE_APPLICATION,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN, /* 5 */

    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_F13,
    SDL_SCANCODE_F14,
    SDL_SCANCODE_F15,
    SDL_SCANCODE_F16, /* 6 */
    SDL_SCANCODE_F17,
    SDL_SCANCODE_F18,
    SDL_SCANCODE_F19,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN, /* 6 */

    SDL_SCANCODE_INTERNATIONAL2,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_INTERNATIONAL1,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN, /* 7 */
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_INTERNATIONAL4,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_INTERNATIONAL5,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_INTERNATIONAL3,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN /* 7 */
};

const SDL_Scancode scancode_rmapping_extended[][2] = {
    { SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_RETURN },
    { SDL_SCANCODE_RALT, SDL_SCANCODE_LALT },
    { SDL_SCANCODE_RCTRL, SDL_SCANCODE_LCTRL },
    { SDL_SCANCODE_KP_DIVIDE, SDL_SCANCODE_SLASH },
    //{SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_CAPSLOCK}
};

const SDL_Scancode scancode_rmapping_nonextended[][2] = { { SDL_SCANCODE_KP_7, SDL_SCANCODE_HOME },
                                                          { SDL_SCANCODE_KP_8, SDL_SCANCODE_UP },
                                                          { SDL_SCANCODE_KP_9, SDL_SCANCODE_PAGEUP },
                                                          { SDL_SCANCODE_KP_4, SDL_SCANCODE_LEFT },
                                                          { SDL_SCANCODE_KP_6, SDL_SCANCODE_RIGHT },
                                                          { SDL_SCANCODE_KP_1, SDL_SCANCODE_END },
                                                          { SDL_SCANCODE_KP_2, SDL_SCANCODE_DOWN },
                                                          { SDL_SCANCODE_KP_3, SDL_SCANCODE_PAGEDOWN },
                                                          { SDL_SCANCODE_KP_0, SDL_SCANCODE_INSERT },
                                                          { SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_DELETE },
                                                          { SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_PRINTSCREEN } };

#ifdef _WIN32
// on win32 we use waitable timers instead of nanosleep
using CREATEWAITABLETIMEREXAFN = decltype(&CreateWaitableTimerExA);
static HANDLE timer;
static CREATEWAITABLETIMEREXAFN pfnCreateWaitableTimerExA;
#endif

#define FRAME_INTERVAL_US_NUMERATOR 1000000
#define FRAME_INTERVAL_US_DENOMINATOR (target_fps)

static inline void do_sleep(const int64_t left) {
#ifdef _WIN32
    static LARGE_INTEGER li;
    li.QuadPart = -left;
    if (timer && SetWaitableTimer(timer, &li, 0, nullptr, nullptr, false)) {
        WaitForSingleObject(timer, INFINITE);
    } else {
        SDL_Delay((Uint32)(left / 10000));
    }
#else
    const timespec spec = { 0, left * 100 };
    nanosleep(&spec, nullptr);
#endif
}

static bool is_fullscreen(void) {
    return (SDL_GetWindowFlags(wnd) & SDL_WINDOW_FULLSCREEN) != 0;
}

// Extending the window one pixel above the monitor avoids black frames
// in some screen capture applications. OpenGL counts rows from the bottom.
static void extend_past_monitor(void) {
#ifdef _WIN32
    SDL_SysWMinfo info;
    SDL_Rect bounds;

    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(wnd, &info) && SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(wnd), &bounds) == 0) {
        SetWindowPos(info.info.win.window, NULL, bounds.x, bounds.y - 1, bounds.w, bounds.h + 1,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
#endif
}

#ifdef _WIN32
void gfx_show_game_window(void) {
    // Present a complete frame at the saved size before Windows can paint the window.
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(wnd);
    SDL_ShowWindow(wnd);
    // SDL applies a hidden window's desktop fullscreen mode when it becomes visible.
    if (is_fullscreen()) {
        extend_past_monitor();
    }
}
#endif

static void set_fullscreen(bool on, bool call_callback) {
    if (is_fullscreen() == on || SDL_SetWindowFullscreen(wnd, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        return;
    }
    if (on) {
        extend_past_monitor();
    }
    if (call_callback && on_fullscreen_changed_callback) {
        on_fullscreen_changed_callback(on);
    }
}

int window_monitor_count(void) {
    return SDL_GetNumVideoDisplays();
}

const char *window_monitor_name(int monitor) {
    const char *name = SDL_GetDisplayName(monitor);

    return (name != NULL) ? name : "Monitor";
}

void window_monitor_size(int monitor, int *width, int *height) {
    SDL_DisplayMode mode;

    *width = 0;
    *height = 0;
    if (SDL_GetDesktopDisplayMode(monitor, &mode) == 0) {
        *width = mode.w;
        *height = mode.h;
    }
}

void window_place(int monitor, bool fullscreen, int width, int height) {
    if (fullscreen && is_fullscreen() && SDL_GetWindowDisplayIndex(wnd) == monitor) {
        return;
    }
    if (SDL_SetWindowFullscreen(wnd, 0) != 0) {
        return;
    }
    if (!fullscreen) {
        SDL_SetWindowSize(wnd, width, height);
    }
#ifdef _WIN32
    // SDL defers the fullscreen resize until show. Size the first black frame now.
    else if (SDL_GetWindowFlags(wnd) & SDL_WINDOW_HIDDEN) {
        SDL_Rect bounds;
        if (SDL_GetDisplayBounds(monitor, &bounds) == 0) {
            SDL_SetWindowSize(wnd, bounds.w, bounds.h);
        }
    }
#endif
    SDL_SetWindowPosition(wnd, SDL_WINDOWPOS_CENTERED_DISPLAY(monitor), SDL_WINDOWPOS_CENTERED_DISPLAY(monitor));
    if (fullscreen && SDL_SetWindowFullscreen(wnd, SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
        extend_past_monitor();
    }
}

void window_drawable_size(int *width, int *height) {
    SDL_GL_GetDrawableSize(wnd, width, height);
    *height -= hidden_rows();
}

static uint32_t active_refresh_rate(void) {
    int display_in_use = SDL_GetWindowDisplayIndex(wnd);

    SDL_DisplayMode mode;
    if (display_in_use < 0 || SDL_GetCurrentDisplayMode(display_in_use, &mode) != 0 || mode.refresh_rate <= 0) {
        return 0;
    }
    return mode.refresh_rate;
}

static void gfx_sdl_get_active_window_refresh_rate(uint32_t* refresh_rate) {
    uint32_t rate = active_refresh_rate();
    *refresh_rate = rate ? rate : 60;
}

static void gfx_sdl_init(const char* game_name, const char* gfx_api_name, bool start_in_fullscreen, uint32_t width,
                         uint32_t height, int32_t posX, int32_t posY) {
    int window_width = width;
    int window_height = height;

    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
#ifdef __ANDROID__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#elif defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif

    char title[512];
    snprintf(title, sizeof(title), "%s (%s)", game_name, gfx_api_name);

#ifdef _WIN32
    const bool hidden = true;
#else
    const bool hidden = devtool_is_headless() || setup_active();
#endif
    const Uint32 flags = (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_OPENGL;
    wnd = SDL_CreateWindow(title, posX, posY, window_width, window_height, flags);
    if (!wnd) {
        fprintf(stderr, "Could not open SDL window: %s\n", SDL_GetError());
        exit(EXIT_FAILURE);
    }

    static const int glver[][3] = {
#ifdef __ANDROID__
        { 3, 0, SDL_GL_CONTEXT_PROFILE_ES },
#elif defined(__APPLE__)
        { 3, 2, SDL_GL_CONTEXT_PROFILE_CORE },
#else
        { 3, 0, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY },
        { 3, 2, SDL_GL_CONTEXT_PROFILE_CORE },
#endif
    };

    ctx = NULL;
    int vmin = 0, vmaj = 0;
    for (size_t i = 0; i < sizeof(glver) / sizeof(*glver); ++i) {
        vmaj = glver[i][0];
        vmin = glver[i][1];
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, vmaj);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, vmin);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, glver[i][2]);
        ctx = SDL_GL_CreateContext(wnd);
        if (!ctx) {
            printf("GL: could not create GL%d.%d context: %s\n", vmaj, vmin, SDL_GetError());
        } else {
            break;
        }
    }

    if (!ctx) {
        fprintf(stderr, "Could not create an OpenGL context: %s\n", SDL_GetError());
        exit(EXIT_FAILURE);
    }

    if (SDL_GL_MakeCurrent(wnd, ctx) != 0) {
        fprintf(stderr, "Could not activate the OpenGL context: %s\n", SDL_GetError());
        exit(EXIT_FAILURE);
    }
    SDL_GL_SetSwapInterval(1);

    qpc_freq = SDL_GetPerformanceFrequency();

#ifdef _WIN32
    // this function is only present on Vista+, so try to import it from kernel32 by hand
    pfnCreateWaitableTimerExA = (CREATEWAITABLETIMEREXAFN)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateWaitableTimerExA");
    if (pfnCreateWaitableTimerExA) {
        // function exists, try to create a hires timer
        timer = pfnCreateWaitableTimerExA(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (timer) {
            // Reserve less busy time when the sleep has a high-resolution deadline.
            spin_100ns = 10000;
        }
    }
    if (!timer) {
        // no function or hires timers not supported, fallback to lower resolution timer
        timer = CreateWaitableTimerA(nullptr, false, nullptr);
    }
#endif

    set_fullscreen(start_in_fullscreen && !devtool_is_headless(), false);

    for (size_t i = 0; i < sizeof(windows_scancode_table) / sizeof(SDL_Scancode); i++) {
        inverted_scancode_table[windows_scancode_table[i]] = i;
    }

    for (size_t i = 0; i < sizeof(scancode_rmapping_extended) / sizeof(scancode_rmapping_extended[0]); i++) {
        inverted_scancode_table[scancode_rmapping_extended[i][0]] =
            inverted_scancode_table[scancode_rmapping_extended[i][1]] + 0x100;
    }

    for (size_t i = 0; i < sizeof(scancode_rmapping_nonextended) / sizeof(scancode_rmapping_nonextended[0]); i++) {
        inverted_scancode_table[scancode_rmapping_nonextended[i][0]] =
            inverted_scancode_table[scancode_rmapping_nonextended[i][1]];
        inverted_scancode_table[scancode_rmapping_nonextended[i][1]] += 0x100;
    }
}

static void gfx_sdl_close(void) {
#ifdef _WIN32
    if (timer) {
        CloseHandle(timer);
        timer = nullptr;
    }
#endif
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(wnd);
    ctx = nullptr;
    wnd = nullptr;
}

static void gfx_sdl_set_fullscreen_changed_callback(void (*on_fullscreen_changed)(bool is_now_fullscreen)) {
    on_fullscreen_changed_callback = on_fullscreen_changed;
}

static void gfx_sdl_get_dimensions(uint32_t* width, uint32_t* height) {
    int w, h;
    window_drawable_size(&w, &h);
    *width = w;
    *height = h;
}

static inline void sync_framerate_with_timer(void);

static void reset_sync_check(void) {
    sync_refresh = active_refresh_rate();
    sync_sample = 0;
    sync_frames = 0;
    target_fps = 0;
}

// A compositor can accept swap interval one without limiting presentation.
// In Auto, time a group of frames to allow for a short render queue. Only
// use the timer if swaps consistently outrun the display by a wide margin.
static void check_sync_rate(void) {
    constexpr int frames = 32;
    if (target_fps) {
        sync_framerate_with_timer();
    } else if (++sync_frames == frames) {
        uint64_t now = SDL_GetPerformanceCounter();
        if (sync_sample && now - sync_sample < frames * qpc_freq * 3 / (4 * sync_refresh)) {
            target_fps = sync_refresh;
        }
        sync_sample = now;
        sync_frames = 0;
    }
}

static uint64_t qpc_to_100ns(uint64_t qpc) {
    return qpc / qpc_freq * 10000000 + qpc % qpc_freq * 10000000 / qpc_freq;
}

static void gameplay_button(const SDL_Event& event) {
    if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
        // A repeat of a key still down after typing must not become a fresh press.
        if (event.key.keysym.sym != SDLK_F2 && !event.key.repeat) {
            input_set(inverted_scancode_table[event.key.keysym.scancode], event.type == SDL_KEYDOWN ? 1.0f : 0.0f);
        }
    } else {
        // SDL numbers the buttons left, middle, right and the game left, right, middle
        static const int order[] = { 0, 0, 2, 1, 3, 4 };
        if (event.button.button < sizeof(order) / sizeof(order[0])) {
            input_set(INPUT_MOUSE_BUTTON + order[event.button.button], event.type == SDL_MOUSEBUTTONDOWN ? 1.0f : 0.0f);
        }
    }
}

static void gfx_sdl_handle_events(void) {
    SDL_Event event;
    if (sync_refresh) {
        check_sync_rate(); // Wait before sampling input.
    }
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_DROPFILE:
            case SDL_DROPTEXT:
                SDL_free(event.drop.file);
                continue;
            case SDL_KEYDOWN:
            case SDL_KEYUP:
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                gameplay_button(event);
                break;
            case SDL_MOUSEWHEEL:
                if (event.wheel.y != 0) {
                    const Sint64 steps = event.wheel.y;
                    bool up = (steps > 0) != (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
                    input_pulse(up ? INPUT_WHEEL_UP : INPUT_WHEEL_DOWN, (unsigned int)(steps > 0 ? steps : -steps));
                }
                break;
            case SDL_TEXTINPUT:
                input_type_text(event.text.text);
                break;
        }
        if (debugmenu_process_event(&event)) {
            continue;
        }
        switch (event.type) {
            case SDL_KEYDOWN:
                if (!event.key.repeat && event.key.keysym.sym == SDLK_RETURN && (event.key.keysym.mod & KMOD_ALT)) {
                    // alt-enter received, switch fullscreen state
                    set_fullscreen(!is_fullscreen(), true);
                }
                break;
            case SDL_MOUSEMOTION:
                if (mouse_captured) {
                    mouse_motion(event.motion.xrel, event.motion.yrel);
                }
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                    event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    if (sync_refresh && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                        reset_sync_check();
                    }
                    mouse_update_capture();
                    input_release_all();
                }
                if (event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
                    configMonitor = event.window.data1;
                    port_apply_frame_rate();
                }
                if (event.window.event == SDL_WINDOWEVENT_CLOSE && event.window.windowID == SDL_GetWindowID(wnd)) {
                    // We listen specifically for main window close because closing main window
                    // on macOS does not trigger SDL_Quit.
                    port_quit();
                }
                break;
            case SDL_QUIT:
                port_quit();
                break;
        }
    }
}

static inline void sync_framerate_with_timer(void) {
    uint64_t t;
    t = qpc_to_100ns(SDL_GetPerformanceCounter());

    const int64_t next = previous_time + 10 * FRAME_INTERVAL_US_NUMERATOR / FRAME_INTERVAL_US_DENOMINATOR;
    int64_t left = next - t;
    // We want to exit a bit early, so we can busy-wait the rest to never miss the deadline
    left -= spin_100ns;
    if (left > 0) {
        do_sleep(left);
    }

    do {
        DO_YIELD();
        t = qpc_to_100ns(SDL_GetPerformanceCounter());
    } while ((int64_t)t < next);

    t = qpc_to_100ns(SDL_GetPerformanceCounter());
    if (left > 0 && t - next < 10000) {
        // In case it takes some time for the application to wake up after sleep,
        // or inaccurate timer,
        // don't let that slow down the framerate.
        t = next;
    }
    previous_time = t;
}

static void gfx_sdl_swap_buffers_begin(void) {
    mouse_apply_cursor();
    // Include menu drawing and save previews in this frame's time budget.
    loop_before_swap();
    if (target_fps && !sync_refresh) {
        sync_framerate_with_timer();
    }
    SDL_GL_SwapWindow(wnd);
}

static double gfx_sdl_get_time(void) {
    return SDL_GetPerformanceCounter() / (double)qpc_freq;
}

uint32_t window_milliseconds(void) {
    return (uint32_t)(uint64_t)(gfx_sdl_get_time() * 1000.0);
}

static void gfx_sdl_set_target_fps(int fps) {
    target_fps = fps;
    sync_refresh = 0;
    if (!fps && !devtool_is_headless() && configFrameLimit == FRAME_LIMIT_AUTO && configVsync) {
        reset_sync_check();
    }
}

static bool gfx_sdl_set_swap_interval(int interval) {
    return SDL_GL_SetSwapInterval(interval) == 0;
}

const char *gfx_key_name(int key) {
    for (size_t scancode = 0; scancode < sizeof(inverted_scancode_table) / sizeof(int); scancode++) {
        if (inverted_scancode_table[scancode] == key) {
            return SDL_GetScancodeName((SDL_Scancode)scancode);
        }
    }
    return "?";
}


struct GfxWindowManagerAPI gfx_sdl = {
    gfx_sdl_init,
    gfx_sdl_close,
    gfx_sdl_set_fullscreen_changed_callback,
    gfx_sdl_get_active_window_refresh_rate,
    gfx_sdl_get_dimensions,
    gfx_sdl_handle_events,
    gfx_sdl_swap_buffers_begin,
    gfx_sdl_get_time,
    gfx_sdl_set_target_fps,
    gfx_sdl_set_swap_interval,
};
