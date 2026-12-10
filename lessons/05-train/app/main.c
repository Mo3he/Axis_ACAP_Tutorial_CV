// Computer vision 5: run your own YOLOv5 detector.
//
// The model comes from the train/ folder: a YOLOv5 network you trained on
// your own pictures (or the hard hat sample), exported as an 8-bit TFLite
// file for your camera's chip. ARTPEC-8 and ARTPEC-9 need slightly different
// models, so app/model/ can hold one of each and the app picks the right one.
//
// Unlike lesson 3's detector, YOLOv5 has no post-processing built in. It
// returns one big table of candidate boxes, as 8-bit numbers, and the app
// does the rest:
//
//   1. dequantize   turn each byte back into a real number
//   2. filter       keep candidates the model is sure enough about
//   3. NMS          of overlapping boxes for the same object, keep the best
//
// The log lines look exactly like lesson 3's.

#include <axsdk/axparameter.h>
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

#define APP_NAME "cv_yolo"
#define LABELS_PATH "model/labels.txt"
#define IOU_THRESHOLD 0.45f
#define MAX_CANDIDATES 300

// Each larod device, and the model trained for it. The CPU can run either.
static const struct {
    const char* device;
    const char* model;
} DEVICES[] = {
    {"a9-dlpu-tflite", "artpec9"},
    {"axis-a8-dlpu-tflite", "artpec8"},
    {"cpu-tflite", "artpec9"},
    {"cpu-tflite", "artpec8"},
};

typedef struct {
    float x0, y0, x1, y1;  // box corners, 0.0 to 1.0
    float score;
    unsigned cls;
} Detection;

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

// Picks the first device that exists on this camera and has a model in
// app/model/. Returns the model's name, such as "artpec9".
static const char* pick_device(larodConnection* conn, const larodDevice** device) {
    larodError* error = NULL;
    for (size_t i = 0; i < G_N_ELEMENTS(DEVICES); i++) {
        g_autofree gchar* path = g_strdup_printf("model/%s.tflite", DEVICES[i].model);
        *device                = larodGetDevice(conn, DEVICES[i].device, 0, &error);
        larodClearError(&error);
        if (*device && g_file_test(path, G_FILE_TEST_EXISTS)) {
            syslog(LOG_INFO, "Using larod device %s with %s", DEVICES[i].device, path);
            return DEVICES[i].model;
        }
    }
    syslog(LOG_ERR, "No model in app/model/ for this camera's AI accelerator");
    exit(EXIT_FAILURE);
}

// The export step writes "scale zero_point" next to each model: the numbers
// that turn the model's 8-bit output back into real values.
static void load_quantization(const char* model, float* scale, int* zero_point) {
    g_autofree gchar* path = g_strdup_printf("model/%s.txt", model);
    g_autofree gchar* text = NULL;
    if (!g_file_get_contents(path, &text, NULL, NULL) ||
        sscanf(text, "%f %d", scale, zero_point) != 2) {
        syslog(LOG_ERR, "Could not read the scale and zero point from %s", path);
        exit(EXIT_FAILURE);
    }
}

static larodModel* load_model(larodConnection* conn, const larodDevice* device, int fd) {
    larodError* error = NULL;
    for (int attempt = 1; attempt <= 50; attempt++) {
        larodModel* model =
            larodLoadModel(conn, fd, device, LAROD_ACCESS_PRIVATE, APP_NAME, NULL, &error);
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

// A larod "preprocessing model" converts and scales images instead of running
// a neural network. This one turns an NV12 frame into an RGB model input.
static larodModel* create_preprocessing(larodConnection* conn,
                                        unsigned in_w,
                                        unsigned in_h,
                                        unsigned in_pitch,
                                        unsigned out_w,
                                        unsigned out_h,
                                        unsigned out_pitch) {
    larodError* error = NULL;
    larodMap* map     = larodCreateMap(&error);
    if (!map || !larodMapSetStr(map, "image.input.format", "nv12", &error) ||
        !larodMapSetIntArr2(map, "image.input.size", in_w, in_h, &error) ||
        !larodMapSetInt(map, "image.input.row-pitch", in_pitch, &error) ||
        !larodMapSetStr(map, "image.output.format", "rgb-interleaved", &error) ||
        !larodMapSetIntArr2(map, "image.output.size", out_w, out_h, &error) ||
        !larodMapSetInt(map, "image.output.row-pitch", out_pitch, &error)) {
        fail("Could not describe the preprocessing", error);
    }
    // cpu-proc exists on every camera and is fast enough for small images.
    const larodDevice* cpu = larodGetDevice(conn, "cpu-proc", 0, &error);
    if (!cpu) {
        fail("No cpu-proc device", error);
    }
    larodModel* pp = larodLoadModel(conn, -1, cpu, LAROD_ACCESS_PRIVATE, "", map, &error);
    if (!pp) {
        fail("Could not create the preprocessing", error);
    }
    larodDestroyMap(&map);
    return pp;
}

// How much two boxes overlap: the shared area divided by the combined area.
static float iou(const Detection* a, const Detection* b) {
    float w     = MIN(a->x1, b->x1) - MAX(a->x0, b->x0);
    float h     = MIN(a->y1, b->y1) - MAX(a->y0, b->y0);
    float inter = w > 0 && h > 0 ? w * h : 0;
    float total = (a->x1 - a->x0) * (a->y1 - a->y0) + (b->x1 - b->x0) * (b->y1 - b->y0) - inter;
    return total > 0 ? inter / total : 0;
}

static int by_score(const void* a, const void* b) {
    float d = ((const Detection*)b)->score - ((const Detection*)a)->score;
    return (d > 0) - (d < 0);
}

// Turns YOLOv5's raw output into a short list of objects. Each of the `rows`
// candidates is 5 + classes bytes: x, y, w, h (box center and size),
// objectness (is there anything here?), then one score per class.
static size_t parse_yolo(const uint8_t* raw,
                         size_t rows,
                         size_t num_classes,
                         float scale,
                         int zero_point,
                         float threshold,
                         Detection* found) {
    size_t row_size = 5 + num_classes;
    size_t count    = 0;
#define VALUE(byte) (((int)(byte) - zero_point) * scale)  // 1. dequantize
    for (size_t r = 0; r < rows; r++) {
        const uint8_t* row = raw + r * row_size;
        float objectness   = VALUE(row[4]);
        if (objectness < threshold) {
            continue;  // most rows are empty background: skip them early
        }
        unsigned best_cls = 0;
        float best        = 0;
        for (size_t c = 0; c < num_classes; c++) {
            float p = VALUE(row[5 + c]);
            if (p > best) {
                best     = p;
                best_cls = c;
            }
        }
        float score = objectness * best;  // 2. filter
        if (score < threshold) {
            continue;
        }
        float x = VALUE(row[0]), y = VALUE(row[1]);
        float w = VALUE(row[2]), h = VALUE(row[3]);
        found[count++] = (Detection){x - w / 2, y - h / 2, x + w / 2, y + h / 2, score, best_cls};
        if (count == MAX_CANDIDATES) {
            break;
        }
    }
#undef VALUE
    // 3. Non-maximum suppression: best first, and drop any later box of the
    //    same class that mostly overlaps one already kept.
    qsort(found, count, sizeof(*found), by_score);
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        gboolean duplicate = FALSE;
        for (size_t k = 0; k < kept && !duplicate; k++) {
            duplicate = found[k].cls == found[i].cls && iou(&found[k], &found[i]) > IOU_THRESHOLD;
        }
        if (!duplicate) {
            found[kept++] = found[i];
        }
    }
    return kept;
}

// MinConfidence, as the camera last sent it. Asking the camera each second,
// with ax_parameter_get(), can stall the app: right after several settings
// were saved at once, the camera took a whole minute to answer, and no frames
// were looked at meanwhile. So the app asks once, at the start, and the camera
// calls on_min_confidence() with each new value. The call comes from
// g_main_context_iteration() in the frame loop.
static float min_confidence = 0.4f;

static void on_min_confidence(const gchar* name, const gchar* value, gpointer user_data) {
    (void)name;
    (void)user_data;
    if (value) {
        min_confidence = CLAMP(atoi(value), 1, 99) / 100.0f;
    }
}

static void watch_min_confidence(AXParameter* params) {
    gchar* value = NULL;
    if (ax_parameter_get(params, "MinConfidence", &value, NULL)) {
        on_min_confidence("MinConfidence", value, NULL);
    }
    g_free(value);
    GError* error = NULL;
    if (!ax_parameter_register_callback(params, "MinConfidence", on_min_confidence, NULL, &error)) {
        syslog(LOG_WARNING, "Could not watch MinConfidence: %s", error->message);
        g_error_free(error);
    }
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    larodError* error   = NULL;
    GError* perror      = NULL;
    AXParameter* params = ax_parameter_new(APP_NAME, &perror);
    if (!params) {
        syslog(LOG_ERR, "Could not open parameters: %s", perror->message);
        return EXIT_FAILURE;
    }
    watch_min_confidence(params);
    size_t num_labels = 0;
    gchar** labels    = load_labels(&num_labels);

    // 1. Load the model, exactly as in lesson 2.
    larodConnection* conn = NULL;
    if (!larodConnect(&conn, &error)) {
        fail("Could not connect to larod", error);
    }
    const larodDevice* device = NULL;
    const char* model_name    = pick_device(conn, &device);
    float scale               = 0;
    int zero_point            = 0;
    load_quantization(model_name, &scale, &zero_point);
    g_autofree gchar* model_path = g_strdup_printf("model/%s.tflite", model_name);
    int model_fd                 = open(model_path, O_RDONLY);
    if (model_fd < 0) {
        syslog(LOG_ERR, "Could not open %s: %s", model_path, strerror(errno));
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Loading model (the first load on a camera can take a minute)");
    double t0         = now_ms();
    larodModel* model = load_model(conn, device, model_fd);
    syslog(LOG_INFO, "Model loaded in %.0f ms", now_ms() - t0);

    size_t num_inputs = 0, num_outputs = 0;
    larodTensor** inputs = larodAllocModelInputs(conn, model, 0, &num_inputs, NULL, &error);
    larodTensor** outputs = larodAllocModelOutputs(
        conn, model, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &num_outputs, NULL, &error);
    if (!inputs || !outputs) {
        fail("Could not allocate tensors", error);
    }
    if (num_outputs != 1) {
        syslog(LOG_ERR, "Expected one model output (a YOLOv5 model), got %zu", num_outputs);
        return EXIT_FAILURE;
    }

    const larodTensorDims* dims       = larodGetTensorDims(inputs[0], &error);
    const larodTensorPitches* pitches = larodGetTensorPitches(inputs[0], &error);
    if (!dims || !pitches || dims->len != 4) {
        fail("Unexpected input tensor shape", error);
    }
    unsigned model_h        = dims->dims[1];
    unsigned model_w        = dims->dims[2];
    size_t tensor_row_pitch = pitches->pitches[2];
    syslog(LOG_INFO, "Model input %ux%u RGB", model_w, model_h);

    // The output is [1, rows, 5 + classes]: for a 416x416 model, 10647 rows.
    const larodTensorDims* out_dims = larodGetTensorDims(outputs[0], &error);
    if (!out_dims || out_dims->len != 3 || out_dims->dims[2] != 5 + num_labels) {
        syslog(LOG_ERR, "The model's output doesn't match %zu labels in %s", num_labels, LABELS_PATH);
        return EXIT_FAILURE;
    }
    size_t rows      = out_dims->dims[1];
    size_t out_size  = 0;
    const uint8_t* raw = map_tensor(outputs[0], PROT_READ, &out_size);
    Detection found[MAX_CANDIDATES];
    syslog(LOG_INFO, "Output: %zu candidates x (5 + %zu classes), scale %g, zero point %d", rows,
           num_labels, scale, zero_point);

    // 2. Ask for YUV frames at the model's input size. For a square size
    //    the camera crops the middle of a wide view, so the edges are not seen.
    g_autoptr(GError) gerror   = NULL;
    g_autoptr(VdoMap) settings = vdo_map_new();
    VdoPair32u resolution      = {.w = model_w, .h = model_h};
    vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
    vdo_map_set_string(settings, "subformat", "NV12");
    vdo_map_set_pair32u(settings, "resolution", resolution);
    vdo_map_set_double(settings, "framerate", 10.0);
    vdo_map_set_uint32(settings, "buffer.count", 2);
    g_autoptr(VdoStream) stream = vdo_stream_new(settings, NULL, &gerror);
    if (!stream) {
        syslog(LOG_ERR, "Could not create the VDO stream: %s", gerror->message);
        return EXIT_FAILURE;
    }
    // The camera may round the size; use what it actually delivers.
    g_autoptr(VdoMap) info = vdo_stream_get_info(stream, &gerror);
    unsigned frame_w       = vdo_map_get_uint32(info, "width", model_w);
    unsigned frame_h       = vdo_map_get_uint32(info, "height", model_h);
    unsigned frame_pitch   = vdo_map_get_uint32(info, "pitch", frame_w);
    syslog(LOG_INFO, "Frames: %ux%u NV12, row pitch %u", frame_w, frame_h, frame_pitch);

    // 3. Preprocessing: NV12 frame in, RGB model input out. Its output tensor
    //    is the model's input, so the RGB image never needs copying.
    larodModel* pp = create_preprocessing(
        conn, frame_w, frame_h, frame_pitch, model_w, model_h, tensor_row_pitch);
    size_t pp_num_inputs = 0, pp_num_outputs = 0;
    larodTensor** pp_inputs = larodAllocModelInputs(
        conn, pp, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &pp_num_inputs, NULL, &error);
    larodTensor** pp_outputs = larodAllocModelOutputs(conn, pp, 0, &pp_num_outputs, NULL, &error);
    if (!pp_inputs || !pp_outputs) {
        fail("Could not allocate preprocessing tensors", error);
    }
    size_t frame_size = 0;
    uint8_t* frame    = map_tensor(pp_inputs[0], PROT_READ | PROT_WRITE, &frame_size);

    larodJobRequest* pp_job = larodCreateJobRequest(
        pp, pp_inputs, pp_num_inputs, pp_outputs, pp_num_outputs, NULL, &error);
    larodJobRequest* job = larodCreateJobRequest(
        model, pp_outputs, pp_num_outputs, outputs, num_outputs, NULL, &error);
    if (!pp_job || !job) {
        fail("Could not create the jobs", error);
    }

    if (!vdo_stream_start(stream, &gerror)) {
        syslog(LOG_ERR, "Could not start the stream: %s", gerror->message);
        return EXIT_FAILURE;
    }

    double last_log = 0;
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
        // An NV12 frame is the Y plane (one byte per pixel) followed by the
        // UV plane (half as many rows), both with the same row pitch.
        memcpy(frame, vdo_buffer_get_data(buffer), MIN(frame_size, vdo_buffer_get_capacity(buffer)));
        if (!vdo_stream_buffer_unref(stream, &buffer, &gerror)) {
            g_clear_error(&gerror);
        }

        double start = now_ms();
        if (!larodRunJob(conn, pp_job, &error)) {
            fail("Preprocessing failed", error);
        }
        if (!larodRunJob(conn, job, &error)) {
            if (error->code == LAROD_ERROR_POWER_NOT_AVAILABLE) {
                larodClearError(&error);
                usleep(100 * 1000);
                continue;
            }
            fail("Inference failed", error);
        }

        // Let GLib do what is waiting, such as calling on_min_confidence().
        while (g_main_context_iteration(NULL, FALSE)) {
        }

        if (now_ms() - last_log < 1000) {
            continue;
        }
        last_log = now_ms();

        // 4. Parse the output (dequantize, filter, NMS) and log what's left.
        size_t shown    = parse_yolo(raw, rows, num_labels, scale, zero_point, min_confidence, found);
        double total_ms = now_ms() - start;
        GString* line   = g_string_new(NULL);
        for (size_t i = 0; i < shown; i++) {
            g_string_append_printf(line, "%s%s %.0f%% at x %.2f-%.2f y %.2f-%.2f", i ? "; " : "",
                                   labels[found[i].cls], found[i].score * 100,
                                   CLAMP(found[i].x0, 0, 1), CLAMP(found[i].x1, 0, 1),
                                   CLAMP(found[i].y0, 0, 1), CLAMP(found[i].y1, 0, 1));
        }
        syslog(LOG_INFO,
               "[%.1f ms] %zu object%s: %s",
               total_ms,
               shown,
               shown == 1 ? "" : "s",
               shown ? line->str : "none above the minimum confidence");
        g_string_free(line, TRUE);
    }

    larodDestroyJobRequest(&job);
    larodDestroyJobRequest(&pp_job);
    larodDestroyTensors(conn, &pp_inputs, pp_num_inputs, NULL);
    larodDestroyTensors(conn, &pp_outputs, pp_num_outputs, NULL);
    larodDestroyModel(&pp);
    larodDestroyTensors(conn, &inputs, num_inputs, NULL);
    larodDestroyTensors(conn, &outputs, num_outputs, NULL);
    larodDestroyModel(&model);
    larodDisconnect(&conn, NULL);
    close(model_fd);
    g_strfreev(labels);
    ax_parameter_free(params);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
