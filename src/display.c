#include "common.h"

#include "configfile.h"
#include "fast3d/gl_api.h"
#include "gamedefs.h"
#include "image.h"
#include "window.h"
#include "display.h"

static const float sRatios[ASPECT_COUNT] = { 0.0f, ORIGINAL_ASPECT, 16.0f / 9.0f, 21.0f / 9.0f };
static const int sWindowHeights[] = { 480, 720, 960, 1080, 1440, 2160 };

static float target_aspect(int width, int height)
{
    float ratio = display_aspect_ratio();

    if (ratio > 0.0f)
        return ratio;
    return (height > 0) ? (float)width / height : sRatios[ASPECT_16_9];
}

static int width_for(int lines, float aspect)
{
    return ((int)(lines * aspect) + 1) & ~1;
}

static bool fits(unsigned int lines, int width, int height, float aspect)
{
    return (height > 0) && (lines > 0) && (lines < (unsigned int)height) && (width_for(lines, aspect) <= width);
}

float display_aspect_ratio(void)
{
    return sRatios[configAspectRatio];
}

static int fitting_heights(int width, int height, float aspect)
{
    int count = 0;

    while ((count < ARRAY_COUNT(sWindowHeights)) && fits(sWindowHeights[count], width, height, aspect))
        count++;
    return MAX(count, 1);
}

int display_count_window_heights(void)
{
    int width, height;

    window_monitor_size(configMonitor, &width, &height);
    return fitting_heights(width, height, target_aspect(width, height));
}

int display_get_window_height(int index)
{
    return sWindowHeights[index];
}

void display_apply(void)
{
    int width, height;
    float aspect;
    int monitors = window_monitor_count();

    if (monitors <= 0)
        return;
    if (configMonitor >= (unsigned int)monitors)
    {
        configMonitor = 0;
        configFullscreen = false;
    }
    window_monitor_size(configMonitor, &width, &height);
    if ((width <= 0) || (height <= 0))
        return;
    aspect = target_aspect(width, height);
    if (!fits(configWindowLines, width, height, aspect))
        configWindowLines = sWindowHeights[fitting_heights(width, height, aspect) - 1];

    window_place(configMonitor, configFullscreen, width_for(configWindowLines, aspect), configWindowLines);
}

unsigned char *display_read_pixels(int x, int y, int width, int height)
{
    unsigned char *pixels = (unsigned char *)malloc((size_t)width * height * IMAGE_RGB24_BYTES);

    if (pixels == NULL)
        return NULL;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels);
    return pixels;
}

unsigned char *display_read_frame(int *width, int *height)
{
    window_drawable_size(width, height);
    return display_read_pixels(0, 0, *width, *height);
}
