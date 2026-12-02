// Computer vision 1: read video frames from the camera with the VDO API.
//
// The app asks VDO for a small YUV (NV12) stream, looks at the Y plane (the
// grayscale part of every frame) and logs two numbers once per second:
//
//   brightness  average pixel value, 0 (black) to 255 (white)
//   motion      how much the picture changed since the last sample
//
// Cover the lens or wave your hand in front of the camera and watch the
// numbers move in the App log. Every vision app starts with this loop.

#include <glib.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <vdo-buffer.h>
#include <vdo-error.h>
#include <vdo-frame.h>
#include <vdo-map.h>
#include <vdo-stream.h>
#include <vdo-types.h>

#define WIDTH 640
#define HEIGHT 360
#define FPS 10.0
// Motion is measured on a coarse grid so camera noise does not count as motion.
#define GRID_W 32
#define GRID_H 18

static volatile sig_atomic_t running = 1;

static void on_signal(int sig) {
    (void)sig;
    running = 0;
}

// Average the Y plane into a small grid. `pitch` is the number of bytes per
// row in memory, which can be larger than the visible width.
static double measure(const uint8_t* y, unsigned width, unsigned height, unsigned pitch,
                      double grid[GRID_H][GRID_W]) {
    double total = 0;
    for (unsigned gy = 0; gy < GRID_H; gy++) {
        for (unsigned gx = 0; gx < GRID_W; gx++) {
            unsigned x0 = gx * width / GRID_W, x1 = (gx + 1) * width / GRID_W;
            unsigned y0 = gy * height / GRID_H, y1 = (gy + 1) * height / GRID_H;
            uint64_t sum = 0;
            for (unsigned row = y0; row < y1; row++) {
                const uint8_t* line = y + (size_t)row * pitch;
                for (unsigned col = x0; col < x1; col++) {
                    sum += line[col];
                }
            }
            grid[gy][gx] = (double)sum / ((x1 - x0) * (y1 - y0));
            total += grid[gy][gx];
        }
    }
    return total / (GRID_W * GRID_H);
}

int main(void) {
    openlog("cv_frames", LOG_PID, LOG_USER);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    g_autoptr(GError) error     = NULL;
    g_autoptr(VdoMap) settings  = vdo_map_new();
    VdoPair32u resolution       = {.w = WIDTH, .h = HEIGHT};

    // Describe the stream we want: YUV in NV12 layout, small, at 10 fps.
    vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
    vdo_map_set_string(settings, "subformat", "NV12");
    vdo_map_set_pair32u(settings, "resolution", resolution);
    vdo_map_set_double(settings, "framerate", FPS);

    g_autoptr(VdoStream) stream = vdo_stream_new(settings, NULL, &error);
    if (!stream) {
        syslog(LOG_ERR, "Could not create the VDO stream: %s", error->message);
        return EXIT_FAILURE;
    }

    // VDO may adjust what we asked for, so read back what we actually got.
    g_autoptr(VdoMap) info = vdo_stream_get_info(stream, &error);
    if (!info) {
        syslog(LOG_ERR, "Could not read stream info: %s", error->message);
        return EXIT_FAILURE;
    }
    unsigned width  = vdo_map_get_uint32(info, "width", WIDTH);
    unsigned height = vdo_map_get_uint32(info, "height", HEIGHT);
    unsigned pitch  = vdo_map_get_uint32(info, "pitch", width);
    syslog(LOG_INFO, "Stream: %ux%u NV12, row pitch %u bytes", width, height, pitch);

    if (!vdo_stream_start(stream, &error)) {
        syslog(LOG_ERR, "Could not start the stream: %s", error->message);
        return EXIT_FAILURE;
    }

    double previous[GRID_H][GRID_W];
    double current[GRID_H][GRID_W];
    bool have_previous = false;
    unsigned frame     = 0;

    while (running) {
        g_autoptr(VdoBuffer) buffer = vdo_stream_get_buffer(stream, &error);
        if (!buffer) {
            // A stop signal interrupts the wait for a frame: just stop.
            if (!running) {
                break;
            }
            if (g_error_matches(error, VDO_ERROR, VDO_ERROR_NO_DATA)) {
                g_clear_error(&error);
                continue;
            }
            // "Expected" errors happen when the camera reconfigures video,
            // for example when someone changes the image rotation.
            if (vdo_error_is_expected(&error)) {
                syslog(LOG_INFO, "Video restarted (%s), exiting", error->message);
                return EXIT_SUCCESS;
            }
            syslog(LOG_ERR, "Could not get a frame: %s", error->message);
            return EXIT_FAILURE;
        }

        // Look at one frame per second and skip the others.
        if (frame++ % (unsigned)FPS == 0) {
            const uint8_t* y  = vdo_buffer_get_data(buffer);
            double brightness = measure(y, width, height, pitch, current);

            double change = 0;
            if (have_previous) {
                for (unsigned gy = 0; gy < GRID_H; gy++) {
                    for (unsigned gx = 0; gx < GRID_W; gx++) {
                        double diff = current[gy][gx] - previous[gy][gx];
                        change += diff < 0 ? -diff : diff;
                    }
                }
                change /= GRID_W * GRID_H;
            }
            memcpy(previous, current, sizeof(previous));
            have_previous = true;

            syslog(LOG_INFO,
                   "brightness %5.1f / 255   motion %5.1f   %s",
                   brightness,
                   change,
                   change > 8 ? "<-- something moved" : "");
        }

        // Give the buffer back so VDO can fill it with a new frame.
        if (!vdo_stream_buffer_unref(stream, &buffer, &error)) {
            if (!vdo_error_is_expected(&error)) {
                syslog(LOG_ERR, "Could not return the buffer: %s", error->message);
                return EXIT_FAILURE;
            }
            g_clear_error(&error);
        }
    }

    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
