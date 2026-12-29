#include <SDL.h>
#include <ultra64.h>
#include "controller_sdl.h"
#include "configfile.h"
#include "devtool.h"
#include "input.h"

#define FULL_PUSH    32767
#define PERCENT_FULL 100
#define TRIGGER_DEAD 4960

static SDL_GameController *sPads[INPUT_PADS];
static bool init_ok;

void pads_close(void)
{
    for (int i = 0; i < INPUT_PADS; ++i)
    {
        if (sPads[i])
            SDL_GameControllerClose(sPads[i]);
        sPads[i] = NULL;
    }
    init_ok = false;
}

const char *input_pad_name(int pad)
{
    return (sPads[pad] != NULL) ? SDL_GameControllerName(sPads[pad]) : NULL;
}

void input_pad_rumble(int pad, float low, float high, int milliseconds)
{
    if (sPads[pad] != NULL)
        SDL_GameControllerRumble(sPads[pad], (Uint16)(low * 0xFFFF), (Uint16)(high * 0xFFFF), milliseconds);
}

static bool opened(SDL_JoystickID id)
{
    for (int pad = 0; pad < INPUT_PADS; pad++)
        if ((sPads[pad] != NULL) && (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sPads[pad])) == id))
            return true;
    return false;
}

static void close_detached(void)
{
    for (int pad = 0; pad < INPUT_PADS; pad++)
    {
        if ((sPads[pad] == NULL) || SDL_GameControllerGetAttached(sPads[pad]))
            continue;

        input_pad_disconnected(pad);
        SDL_GameControllerClose(sPads[pad]);
        sPads[pad] = NULL;
        for (int code = INPUT_PAD_BUTTON; code < INPUT_CODE_COUNT; code++)
            input_set_pad(pad, code, 0.0f);
    }
}

static void open_attached(void)
{
    for (int i = 0; i < SDL_NumJoysticks(); i++)
    {
        if (opened(SDL_JoystickGetDeviceInstanceID(i)) || !SDL_IsGameController(i))
            continue;

        for (int pad = 0; pad < INPUT_PADS; pad++)
        {
            if (sPads[pad] == NULL)
            {
                sPads[pad] = SDL_GameControllerOpen(i);
                break;
            }
        }
    }
}

static int dead_zone(int axis)
{
    unsigned int percent;

    if ((axis == SDL_CONTROLLER_AXIS_LEFTX) || (axis == SDL_CONTROLLER_AXIS_LEFTY))
        percent = configLeftStickDeadZone;
    else if ((axis == SDL_CONTROLLER_AXIS_RIGHTX) || (axis == SDL_CONTROLLER_AXIS_RIGHTY))
        percent = configRightStickDeadZone;
    else
        return TRIGGER_DEAD;
    return (FULL_PUSH * percent) / PERCENT_FULL;
}

static void read_pad(int pad)
{
    for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++)
        input_set_pad(pad, INPUT_PAD_BUTTON + i, SDL_GameControllerGetButton(sPads[pad], (SDL_GameControllerButton)i) ? 1.0f : 0.0f);

    for (int i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++)
    {
        int value = SDL_GameControllerGetAxis(sPads[pad], (SDL_GameControllerAxis)i);
        int dead = dead_zone(i);
        float magnitude = 0.0f;

        /* The -32768 endpoint gives a magnitude just above 1. See MAX_RECORDED_INPUT in demo.c. */
        if (abs(value) > dead)
            magnitude = (abs(value) - dead) / (float)(FULL_PUSH - dead);
        input_set_pad(pad, PAD_AXIS_NEG(i), (value < 0) ? magnitude : 0.0f);
        input_set_pad(pad, PAD_AXIS_POS(i), (value > 0) ? magnitude : 0.0f);
    }
}

void input_poll_pads(void)
{
    if (!init_ok)
        return;

    SDL_GameControllerUpdate();
    close_detached();
    open_attached();
    for (int i = 0; i < INPUT_PADS; i++)
        if (sPads[i] != NULL)
            read_pad(i);
}

/* Physical devices are assigned by the OC input layer. The game sees
   four logical ports even when only the keyboard is present. */
void osContGetQuery(OSContStatus *ports)
{
    for (int i = 0; i < INPUT_PADS; ++i)
        ports[i] = (OSContStatus){ CONT_TYPE_NORMAL, 0, 0 };
}

s32 osContInit(OSMesgQueue *queue, u8 *pattern, OSContStatus *ports)
{
    if (!devtool_is_headless() && !init_ok)
    {
        init_ok = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
        if (!init_ok)
            fprintf(stderr, "Controller input unavailable: %s\n", SDL_GetError());
    }
    osContGetQuery(ports);
    *pattern = (1 << INPUT_PADS) - 1;
    return 0;
}

s32 osContStartQuery(OSMesgQueue *queue) { return 0; }
s32 osContStartReadData(OSMesgQueue *queue) { return 0; }

void osContGetReadData(OSContPad *pads)
{
    for (int i = 0; i < INPUT_PADS; ++i)
        pads[i] = (OSContPad){0};
    input_frame();
}
