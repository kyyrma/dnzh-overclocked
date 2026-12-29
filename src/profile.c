#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "fast3d/gl_api.h"

#include "configfile.h"
#include "devtool.h"
#include "gamedefs.h"
#include "fast3d/gfx_api.h"
#include "player_state.h"
#include "profile.h"
#include "window.h"

#define WORST_FRAMES    12
#define WORST_APART     30
#define FRAMES_ROOM_MIN 4096
#define LABEL           "%-28s"

typedef struct {
    f32 ms[PROFILE_PHASE_COUNT];
    f32 total;
    s32 counts[PROFILE_COUNTER_COUNT];
    s32 tick;
    char place[DEVTOOL_PLACE_LENGTH];
} Frame;

typedef struct {
    f64 mean;
    f32 median, p95, p99, most;
} Spread;

#define LABEL_OF(name, label) label,
static const char *const sPhaseLabels[] = { PROFILE_PHASES(LABEL_OF) };
static const char *const sCounterLabels[] = { PROFILE_COUNTERS(LABEL_OF) };

static const char *sPath;
static Frame *sFrames, sNow;
static s32 sFrameCount, sFrameRoom;
static s32 sPhase, sTicks;
static u64 sEntered;
static bool sInPlay, sDropped;

static int by_value(const void *a, const void *b)
{
    f32 one = *(const f32 *)a, other = *(const f32 *)b;

    return (one > other) - (one < other);
}

static int by_total(const void *a, const void *b)
{
    f32 one = sFrames[*(const s32 *)a].total, other = sFrames[*(const s32 *)b].total;

    return (one < other) - (one > other);
}

static Spread spread(f32 *values, s32 count)
{
    Spread found = { 0 };
    s32 i;

    if (count == 0)
        return found;
    qsort(values, count, sizeof(values[0]), by_value);
    for (i = 0; i < count; i++)
        found.mean += values[i];
    found.mean /= count;
    found.median = values[count / 2];
    found.p95 = values[(s32)((count - 1) * 0.95)];
    found.p99 = values[(s32)((count - 1) * 0.99)];
    found.most = values[count - 1];
    return found;
}

static f64 slowest_rate(const f32 *sorted, s32 count, f64 part)
{
    s32 slow = MAX((s32)(count * part), 1);
    f64 ms = 0.0;
    s32 i;

    for (i = count - slow; i < count; i++)
        ms += sorted[i];
    return 1000.0 * slow / ms;
}

static void print_spread(FILE *file, const char *label, Spread found, f64 whole)
{
    fprintf(file, LABEL " %9.3f", label, found.mean);
    if (whole > 0.0)
        fprintf(file, " %6.1f%%", 100.0 * found.mean / whole);
    else
        fprintf(file, "        ");
    fprintf(file, " %9.3f %9.3f %9.3f %9.3f\n", found.median, found.p95, found.p99, found.most);
}

static void print_times(FILE *file, f32 *values)
{
    Spread whole;
    f64 seconds = 0.0;
    int width, height;
    s32 i, phase, counter;

    for (i = 0; i < sFrameCount; i++)
        seconds += (values[i] = sFrames[i].total) / 1000.0;
    whole = spread(values, sFrameCount);

    window_drawable_size(&width, &height);
    fprintf(file, "PROFILE %s\n", sPath);
    fprintf(file, "%d frames and %d game ticks in %.2f seconds, drawn at %d by %d with %d samples requested, "
            "%u effective on the last game target\n\n",
            sFrameCount, sTicks, seconds, width, height, MAX((int)configAntialiasing, 1), gfx_msaa_level);
    fprintf(file, "frames per second: %.1f on average, %.1f in the slowest 1%%, %.1f in the slowest 0.1%%\n\n",
            sFrameCount / seconds, slowest_rate(values, sFrameCount, 0.01), slowest_rate(values, sFrameCount, 0.001));

    fprintf(file, LABEL " %9s %7s %9s %9s %9s %9s\n", "MILLISECONDS PER FRAME", "mean", "share", "median", "p95", "p99",
            "max");
    print_spread(file, "whole frame", whole, 0.0);
    for (phase = 0; phase < PROFILE_PHASE_COUNT; phase++)
    {
        for (i = 0; i < sFrameCount; i++)
            values[i] = sFrames[i].ms[phase];
        print_spread(file, sPhaseLabels[phase], spread(values, sFrameCount), whole.mean);
    }

    fprintf(file, "\nDraw calls and triangles count Fast3D batches and their submitted triangles.\n");
    fprintf(file, "Shader compiles count new combiner programs. Edge redraws and postprocessing are excluded.\n");
    fprintf(file, "\n" LABEL " %9s %7s %9s %9s %9s %9s\n", "COUNTS PER FRAME", "mean", "", "median", "p95", "p99",
            "max");
    for (counter = 0; counter < PROFILE_COUNTER_COUNT; counter++)
    {
        for (i = 0; i < sFrameCount; i++)
            values[i] = (f32)sFrames[i].counts[counter];
        print_spread(file, sCounterLabels[counter], spread(values, sFrameCount), 0.0);
    }
}

static void print_slowest(FILE *file, s32 *order)
{
    s32 listed = 0, selected[WORST_FRAMES];
    s32 i, earlier, phase;

    for (i = 0; i < sFrameCount; i++)
        order[i] = i;
    qsort(order, sFrameCount, sizeof(order[0]), by_total);

    fprintf(file, "\nSLOWEST FRAMES, at least %d frames apart\n", WORST_APART);
    fprintf(file, "%8s %8s %9s  %-34s %s\n", "frame", "tick", "ms", "longest phase", "place");
    for (i = 0; (i < sFrameCount) && (listed < WORST_FRAMES); i++)
    {
        const Frame *frame = &sFrames[order[i]];
        s32 longest = 0;

        for (earlier = 0; earlier < listed; earlier++)
            if (abs(selected[earlier] - order[i]) < WORST_APART)
                break;
        if (earlier < listed)
            continue;
        for (phase = 1; phase < PROFILE_PHASE_COUNT; phase++)
            if (frame->ms[phase] > frame->ms[longest])
                longest = phase;
        fprintf(file, "%8d %8d %9.3f  %-24s %9.3f %s\n", order[i], frame->tick, frame->total, sPhaseLabels[longest],
                frame->ms[longest], frame->place);
        selected[listed++] = order[i];
    }
}

static void write_frames(FILE *file)
{
    s32 i, phase, counter;

    fprintf(file, "frame,tick,ms");
    for (phase = 0; phase < PROFILE_PHASE_COUNT; phase++)
        fprintf(file, ",%s", sPhaseLabels[phase]);
    for (counter = 0; counter < PROFILE_COUNTER_COUNT; counter++)
        fprintf(file, ",%s", sCounterLabels[counter]);
    fprintf(file, ",place\n");

    for (i = 0; i < sFrameCount; i++)
    {
        const Frame *frame = &sFrames[i];

        fprintf(file, "%d,%d,%.4f", i, frame->tick, frame->total);
        for (phase = 0; phase < PROFILE_PHASE_COUNT; phase++)
            fprintf(file, ",%.4f", frame->ms[phase]);
        for (counter = 0; counter < PROFILE_COUNTER_COUNT; counter++)
            fprintf(file, ",%d", frame->counts[counter]);
        fprintf(file, ",\"%s\"\n", frame->place);
    }
}

static FILE *open_beside(const char *ending)
{
    char path[512];
    int length = snprintf(path, sizeof(path), "%s%s", sPath, ending);

    if ((length < 0) || ((size_t)length >= sizeof(path)))
        return NULL;
    return fopen(path, "w");
}

static bool report(void)
{
    FILE *summary = NULL, *frames = NULL;
    f32 *values;
    s32 *order;
    bool written = false;

    if (sDropped)
    {
        fprintf(stderr, "profile: ran out of frame storage after %d frames, discarding incomplete trace\n", sFrameCount);
        return false;
    }
    if (sFrameCount == 0)
    {
        fprintf(stderr, "profile: nothing written for %s, 0 frames in play\n", sPath);
        return false;
    }
    values = malloc(sFrameCount * sizeof(values[0]));
    order = malloc(sFrameCount * sizeof(order[0]));
    if ((values != NULL) && (order != NULL))
        summary = open_beside(".txt");
    if (summary != NULL)
        frames = open_beside(".csv");
    if (frames != NULL)
    {
        print_times(summary, values);
        print_slowest(summary, order);
        write_frames(frames);
        written = !ferror(summary) && !ferror(frames);
        if (fclose(frames) != 0)
            written = false;
    }
    if ((summary != NULL) && (fclose(summary) != 0))
        written = false;
    if (written)
        fprintf(stderr, "profile: wrote %s.txt and %s.csv, %d frames\n", sPath, sPath, sFrameCount);
    else
        fprintf(stderr, "profile: failed to write %s.txt and %s.csv, discard incomplete output\n", sPath, sPath);
    free(values);
    free(order);
    return written;
}

static bool keep(const Frame *frame)
{
    if (sFrameCount == sFrameRoom)
    {
        size_t room = MAX((size_t)sFrameRoom * 2, FRAMES_ROOM_MIN);
        Frame *grown;

        if ((room > INT_MAX) || (room > SIZE_MAX / sizeof(sFrames[0])))
            return false;
        grown = realloc(sFrames, room * sizeof(sFrames[0]));
        if (grown == NULL)
            return false;
        sFrames = grown;
        sFrameRoom = (s32)room;
    }
    sFrames[sFrameCount++] = *frame;
    return true;
}

void profile_start(const char *path)
{
    sPath = path;
    sEntered = SDL_GetPerformanceCounter();
}

bool profile_finish(void)
{
    bool written;

    if (sPath == NULL)
        return true;
    written = report();
    sPath = NULL;
    return written;
}

bool profile_on(void)
{
    return sPath != NULL;
}

int profile_phase(int phase)
{
    int interrupted = sPhase;
    u64 now;

    if (sPath == NULL)
        return interrupted;
    now = SDL_GetPerformanceCounter();
    sNow.ms[sPhase] += (f32)((now - sEntered) * 1000.0 / SDL_GetPerformanceFrequency());
    sEntered = now;
    sPhase = phase;
    return interrupted;
}

/* Measure GPU completion separately from the buffer swap. */
void profile_drain(void)
{
    if (sPath == NULL)
        return;
    profile_phase(PROFILE_GRAPHICS_CARD);
    glFinish();
}

void profile_count(int counter, int amount)
{
    if (sPath != NULL)
        sNow.counts[counter] += amount;
}

void profile_frame(void)
{
    s32 phase;

    if (sPath == NULL)
        return;
    profile_phase(PROFILE_EVENTS);
    if (sInPlay && (gGameState == GAME_STATE_PLAY))
    {
        sTicks += sNow.counts[PROFILE_TICKS];
        sNow.tick = sTicks;
        for (phase = 0; phase < PROFILE_PHASE_COUNT; phase++)
            sNow.total += sNow.ms[phase];
        devtool_describe_place(sNow.place, sizeof(sNow.place));
        sDropped = !keep(&sNow);
    }
    memset(&sNow, 0, sizeof(sNow));
    sInPlay = !sDropped && (gGameState == GAME_STATE_PLAY);
    sEntered = SDL_GetPerformanceCounter();
}
