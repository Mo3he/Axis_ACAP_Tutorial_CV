// Computer vision 2: run an image classifier on the camera's AI accelerator.
//
// The four steps of every on-camera vision app:
//
//   1. Load a model with larod on the best AI device the camera has.
//   2. Ask VDO for frames at the model's input size (224x224), or close to it.
//   3. Convert each frame into the model's input tensor and run inference.
//   4. Read the output tensor and turn numbers into labels.
//
// Point the camera at a keyboard, a cup or a car and read the App log.

#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <larod.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>
#include <vdo-buffer.h>
#include <vdo-error.h>
#include <vdo-map.h>
#include <vdo-stream.h>
#include <vdo-types.h>

#define MODEL_PATH "model/model.tflite"
#define LABELS_PATH "model/labels.txt"
#define TOP_N 3

// Best first. The first device the camera has is used.
static const char* const PREFERRED_DEVICES[] = {
    "a9-dlpu-tflite",       // ARTPEC-9 deep learning processing unit
    "axis-a8-dlpu-tflite",  // ARTPEC-8 deep learning processing unit
    "cpu-tflite",           // any camera, slow fallback
};

static volatile sig_atomic_t running = 1;

static void on_signal(int sig) {
    (void)sig;
    running = 0;
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void fail(const char* what, larodError* error) {
    syslog(LOG_ERR, "%s: %s", what, error ? error->msg : "unknown error");
    exit(EXIT_FAILURE);
}

static const larodDevice* pick_device(larodConnection* conn) {
    larodError* error = NULL;
    for (size_t i = 0; i < G_N_ELEMENTS(PREFERRED_DEVICES); i++) {
        const larodDevice* device = larodGetDevice(conn, PREFERRED_DEVICES[i], 0, &error);
        if (device) {
            syslog(LOG_INFO, "Using larod device %s", PREFERRED_DEVICES[i]);
            return device;
        }
        larodClearError(&error);
    }
    syslog(LOG_ERR, "None of the supported larod devices is available");
    exit(EXIT_FAILURE);
}

// The accelerator can be busy powering up right after boot, so retry a while.
static larodModel* load_model(larodConnection* conn, const larodDevice* device, int fd) {
    larodError* error = NULL;
    for (int attempt = 1; attempt <= 50; attempt++) {
        larodModel* model =
            larodLoadModel(conn, fd, device, LAROD_ACCESS_PRIVATE, "cv_classify", NULL, &error);
        if (model) {
            return model;
        }
        if (error->code != LAROD_ERROR_POWER_NOT_AVAILABLE) {
            fail("Could not load the model", error);
        }
        larodClearError(&error);
        syslog(LOG_INFO, "AI accelerator not powered yet, retrying (%d)", attempt);
        usleep(250 * 1000 * attempt);
    }
    syslog(LOG_ERR, "Gave up waiting for the AI accelerator");
    exit(EXIT_FAILURE);
}

// Map a tensor's memory into this process so it can be read or written directly.
static void* map_tensor(larodTensor* tensor, int prot, size_t* size) {
    larodError* error = NULL;
    int fd            = larodGetTensorFd(tensor, &error);
    if (fd == LAROD_INVALID_FD) {
        fail("Could not get tensor fd", error);
    }
    if (!larodGetTensorFdSize(tensor, size, &error)) {
        fail("Could not get tensor size", error);
    }
    void* data = mmap(NULL, *size, prot, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        syslog(LOG_ERR, "Could not map tensor: %s", strerror(errno));
        exit(EXIT_FAILURE);
    }
    return data;
}

// The camera gives frames as NV12 (YUV): a full-size Y plane with the
// brightness, then a half-size plane of U and V pairs with the color, shared
// by each 2x2 block of pixels. The model wants RGB, three bytes per pixel.
// These are the standard BT.601 formulas, in whole numbers.
// If the frame is bigger than the model input, each output pixel takes the
// nearest frame pixel, which scales the picture down at the same time.
static void nv12_to_rgb(const uint8_t* nv12, unsigned frame_w, unsigned frame_h, unsigned pitch,
                        uint8_t* rgb, unsigned width, unsigned height, size_t rgb_pitch) {
    const uint8_t* uv_plane = nv12 + (size_t)pitch * frame_h;
    for (unsigned y = 0; y < height; y++) {
        unsigned fy           = y * frame_h / height;
        const uint8_t* y_row  = nv12 + (size_t)fy * pitch;
        const uint8_t* uv_row = uv_plane + (size_t)(fy / 2) * pitch;
        uint8_t* out          = rgb + y * rgb_pitch;
        for (unsigned x = 0; x < width; x++) {
            unsigned fx = x * frame_w / width;
            int c       = y_row[fx] - 16;
            int d       = uv_row[fx & ~1u] - 128;
            int e       = uv_row[fx | 1u] - 128;
            int r = (298 * c + 409 * e + 128) >> 8;
            int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
            int b = (298 * c + 516 * d + 128) >> 8;
            out[3 * x]     = CLAMP(r, 0, 255);
            out[3 * x + 1] = CLAMP(g, 0, 255);
            out[3 * x + 2] = CLAMP(b, 0, 255);
        }
    }
}

static gchar** load_labels(size_t* count) {
    gchar* text = NULL;
    if (!g_file_get_contents(LABELS_PATH, &text, NULL, NULL)) {
        syslog(LOG_ERR, "Could not read %s", LABELS_PATH);
        exit(EXIT_FAILURE);
    }
    g_strchomp(text);
    gchar** labels = g_strsplit(text, "\n", -1);
    g_free(text);
    *count = g_strv_length(labels);
    return labels;
}

int main(void) {
    openlog("cv_classify", LOG_PID, LOG_USER);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    larodError* error = NULL;
    size_t num_labels = 0;
    gchar** labels    = load_labels(&num_labels);

    // 1. Load the model.
    larodConnection* conn = NULL;
    if (!larodConnect(&conn, &error)) {
        fail("Could not connect to larod", error);
    }
    const larodDevice* device = pick_device(conn);
    int model_fd              = open(MODEL_PATH, O_RDONLY);
    if (model_fd < 0) {
        syslog(LOG_ERR, "Could not open %s: %s", MODEL_PATH, strerror(errno));
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Loading model (the first load on a camera can take a minute)");
    double t0          = now_ms();
    larodModel* model  = load_model(conn, device, model_fd);
    syslog(LOG_INFO, "Model loaded in %.0f ms", now_ms() - t0);

    // Ask larod to allocate input and output tensors that we can map.
    size_t num_inputs = 0, num_outputs = 0;
    larodTensor** inputs = larodAllocModelInputs(
        conn, model, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &num_inputs, NULL, &error);
    if (!inputs) {
        fail("Could not allocate input tensors", error);
    }
    larodTensor** outputs = larodAllocModelOutputs(
        conn, model, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &num_outputs, NULL, &error);
    if (!outputs) {
        fail("Could not allocate output tensors", error);
    }

    // The input is NHWC: batch, height, width, channels (RGB).
    const larodTensorDims* dims       = larodGetTensorDims(inputs[0], &error);
    const larodTensorPitches* pitches = larodGetTensorPitches(inputs[0], &error);
    if (!dims || !pitches || dims->len != 4) {
        fail("Unexpected input tensor shape", error);
    }
    unsigned model_h         = dims->dims[1];
    unsigned model_w         = dims->dims[2];
    size_t tensor_row_pitch  = pitches->pitches[2];
    syslog(LOG_INFO, "Model input %ux%u RGB, %zu output%s", model_w, model_h, num_outputs,
           num_outputs == 1 ? "" : "s");

    size_t input_size = 0, output_size = 0;
    uint8_t* input_data  = map_tensor(inputs[0], PROT_READ | PROT_WRITE, &input_size);
    uint8_t* output_data = map_tensor(outputs[0], PROT_READ, &output_size);
    larodTensorDataType output_type = larodGetTensorDataType(outputs[0], &error);

    larodJobRequest* job =
        larodCreateJobRequest(model, inputs, num_inputs, outputs, num_outputs, NULL, &error);
    if (!job) {
        fail("Could not create the inference job", error);
    }

    // 2. Ask VDO for frames at the model's input size. The camera's image
    //    pipeline does the scaling for free. Some cameras, such as those with
    //    AXIS OS 11, only give the sizes in their own list and pick the
    //    nearest one; the conversion below then scales it to the model's size. NV12 is the format every
    //    Axis device with video can deliver; some can't deliver RGB at all.
    g_autoptr(GError) gerror   = NULL;
    g_autoptr(VdoMap) settings = vdo_map_new();
    VdoPair32u resolution      = {.w = model_w, .h = model_h};
    vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
    vdo_map_set_string(settings, "subformat", "NV12");
    vdo_map_set_pair32u(settings, "resolution", resolution);
    vdo_map_set_double(settings, "framerate", 5.0);
    vdo_map_set_uint32(settings, "buffer.count", 2);

    g_autoptr(VdoStream) stream = vdo_stream_new(settings, NULL, &gerror);
    if (!stream) {
        syslog(LOG_ERR, "Could not create the VDO stream: %s", gerror->message);
        return EXIT_FAILURE;
    }
    g_autoptr(VdoMap) info = vdo_stream_get_info(stream, &gerror);
    unsigned frame_w       = vdo_map_get_uint32(info, "width", 0);
    unsigned frame_h       = vdo_map_get_uint32(info, "height", 0);
    unsigned frame_pitch   = vdo_map_get_uint32(info, "pitch", frame_w);
    if (frame_w < model_w || frame_h < model_h) {
        syslog(LOG_ERR, "VDO gave %ux%u frames, smaller than the model's %ux%u", frame_w, frame_h,
               model_w, model_h);
        return EXIT_FAILURE;
    }
    if (frame_w != model_w || frame_h != model_h) {
        syslog(LOG_INFO, "VDO gave %ux%u frames; scaling them to %ux%u", frame_w, frame_h, model_w,
               model_h);
    }
    if (!vdo_stream_start(stream, &gerror)) {
        syslog(LOG_ERR, "Could not start the stream: %s", gerror->message);
        return EXIT_FAILURE;
    }

    unsigned frame = 0;
    while (running) {
        g_autoptr(VdoBuffer) buffer = vdo_stream_get_buffer(stream, &gerror);
        if (!buffer) {
            // A stop signal interrupts the wait for a frame: just stop.
            if (!running) {
                break;
            }
            if (g_error_matches(gerror, VDO_ERROR, VDO_ERROR_NO_DATA)) {
                g_clear_error(&gerror);
                continue;
            }
            if (vdo_error_is_expected(&gerror)) {
                syslog(LOG_INFO, "Video restarted (%s), exiting", gerror->message);
                break;
            }
            syslog(LOG_ERR, "Could not get a frame: %s", gerror->message);
            return EXIT_FAILURE;
        }

        // 3. Convert the frame straight into the model's input tensor.
        nv12_to_rgb(vdo_buffer_get_data(buffer), frame_w, frame_h, frame_pitch, input_data, model_w,
                    model_h, tensor_row_pitch);
        if (!vdo_stream_buffer_unref(stream, &buffer, &gerror)) {
            g_clear_error(&gerror);
        }

        double start = now_ms();
        if (!larodRunJob(conn, job, &error)) {
            if (error->code == LAROD_ERROR_POWER_NOT_AVAILABLE) {
                larodClearError(&error);
                usleep(100 * 1000);
                continue;
            }
            fail("Inference failed", error);
        }
        double inference_ms = now_ms() - start;

        // 4. The output is one score per class. Find the highest ones.
        if (frame++ % 5 != 0) {
            continue;
        }
        size_t count = output_type == LAROD_TENSOR_DATA_TYPE_FLOAT32 ? output_size / 4
                                                                       : output_size;
        size_t best[TOP_N] = {0};
        float best_score[TOP_N];
        for (int i = 0; i < TOP_N; i++) {
            best_score[i] = -1;
        }
        for (size_t c = 0; c < count; c++) {
            // Quantized models output 0..255; float models output 0..1.
            float score = output_type == LAROD_TENSOR_DATA_TYPE_FLOAT32
                              ? ((float*)output_data)[c]
                              : output_data[c] / 255.0f;
            for (int i = 0; i < TOP_N; i++) {
                if (score > best_score[i]) {
                    memmove(&best_score[i + 1], &best_score[i], (TOP_N - i - 1) * sizeof(float));
                    memmove(&best[i + 1], &best[i], (TOP_N - i - 1) * sizeof(size_t));
                    best_score[i] = score;
                    best[i]       = c;
                    break;
                }
            }
        }
        GString* line = g_string_new(NULL);
        for (int i = 0; i < TOP_N; i++) {
            const char* name = best[i] < num_labels ? labels[best[i]] : "?";
            // Labels can contain commas ("studio couch, day bed"), so separate with |.
            g_string_append_printf(line, "%s%s %.0f%%", i ? " | " : "", name, best_score[i] * 100);
        }
        syslog(LOG_INFO, "[%.1f ms] %s", inference_ms, line->str);
        g_string_free(line, TRUE);
    }

    larodDestroyJobRequest(&job);
    larodDestroyTensors(conn, &inputs, num_inputs, NULL);
    larodDestroyTensors(conn, &outputs, num_outputs, NULL);
    larodDestroyModel(&model);
    larodDisconnect(&conn, NULL);
    close(model_fd);
    g_strfreev(labels);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
