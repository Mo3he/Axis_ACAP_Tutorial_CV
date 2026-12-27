// Computer vision 4: turn detections into camera events.
//
// Lesson 3 found objects and logged them. This app watches for one kind of
// object (the ObjectType setting, "person" by default) and sends a stateful
// event, "Object present", that is on while at least MinCount of them are in
// view. Any camera rule can use it: record video, publish MQTT, show text on
// the video, switch an output.
//
// HoldSeconds keeps the event on for a while after the last sighting, so one
// missed frame doesn't switch it off and on again.
//
// The detection part is lesson 3 unchanged. The new parts are marked NEW.

#include <axsdk/axevent.h>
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

#define APP_NAME "cv_act"
#define APP_LABEL "CV 4 Act"
#define MODEL_PATH "model/model.tflite"
#define LABELS_PATH "model/labels.txt"

// The order the model returns its four output lists in.
enum { OUT_BOXES, OUT_CLASSES, OUT_SCORES, OUT_COUNT, NUM_OUTPUTS };

static const char* const PREFERRED_DEVICES[] = {
    "a9-dlpu-tflite",       // ARTPEC-9
    "axis-a8-dlpu-tflite",  // ARTPEC-8
    "cpu-tflite",           // any camera, slow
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

// NEW: the settings, as the camera last sent them. Asking the camera each
// second, with ax_parameter_get(), can stall the app: right after several
// settings were saved at once, the camera took a whole minute to answer, and
// no frames were looked at meanwhile. So the app asks once, at the start, and
// the camera calls on_setting() with each new value. The call comes from
// g_main_context_iteration() in the frame loop.
typedef struct {
    gchar* object;
    float min_confidence;
    unsigned min_count;
    unsigned hold_seconds;
} Settings;

static void on_setting(const gchar* name, const gchar* value, gpointer data) {
    Settings* settings = data;
    // The name comes as root.<app>.<setting>.
    const char* dot = strrchr(name, '.');
    name            = dot ? dot + 1 : name;
    if (!value) {
        return;
    }
    if (g_strcmp0(name, "ObjectType") == 0) {
        g_free(settings->object);
        settings->object = g_strstrip(g_strdup(value));
    } else if (g_strcmp0(name, "MinConfidence") == 0) {
        settings->min_confidence = CLAMP(atoi(value), 1, 99) / 100.0f;
    } else if (g_strcmp0(name, "MinCount") == 0) {
        settings->min_count = CLAMP(atoi(value), 1, 50);
    } else if (g_strcmp0(name, "HoldSeconds") == 0) {
        settings->hold_seconds = CLAMP(atoi(value), 0, 600);
    }
}

static void watch_settings(AXParameter* params, Settings* settings) {
    *settings = (Settings){g_strdup("person"), 0.5f, 1, 3};
    static const char* const names[] = {"ObjectType", "MinConfidence", "MinCount", "HoldSeconds"};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
        gchar* value = NULL;
        if (ax_parameter_get(params, names[i], &value, NULL)) {
            on_setting(names[i], value, settings);
        }
        g_free(value);
        GError* error = NULL;
        if (!ax_parameter_register_callback(params, names[i], on_setting, settings, &error)) {
            syslog(LOG_WARNING, "Could not watch the setting %s: %s", names[i], error->message);
            g_error_free(error);
        }
    }
}

// NEW: declare a stateful event, as in foundations lesson 3. "active" is the
// state. AXIS OS lets a camera rule use only an event with one data field, so
// the app declares two events: one with "active" alone, and one with "object"
// and "count" too, which tell MQTT and other apps what was seen.
static guint declare(AXEventHandler* events, const char* name, const char* nice_name,
                     gboolean details) {
    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    gboolean off            = FALSE;
    ax_event_key_value_set_add_key_value(set, "topic0", "tnsaxis", "CameraApplicationPlatform",
                                         AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(set, "topic1", "tnsaxis", APP_NAME, AX_VALUE_TYPE_STRING,
                                         NULL);
    ax_event_key_value_set_add_nice_names(set, "topic1", "tnsaxis", APP_NAME, APP_LABEL, NULL);
    ax_event_key_value_set_add_key_value(set, "topic2", "tnsaxis", name, AX_VALUE_TYPE_STRING,
                                         NULL);
    ax_event_key_value_set_add_nice_names(set, "topic2", "tnsaxis", name, nice_name, NULL);
    ax_event_key_value_set_add_key_value(set, "active", NULL, &off, AX_VALUE_TYPE_BOOL, NULL);
    ax_event_key_value_set_mark_as_data(set, "active", NULL, NULL);
    if (details) {
        gint zero = 0;
        ax_event_key_value_set_add_key_value(set, "object", NULL, "", AX_VALUE_TYPE_STRING, NULL);
        ax_event_key_value_set_mark_as_data(set, "object", NULL, NULL);
        ax_event_key_value_set_add_key_value(set, "count", NULL, &zero, AX_VALUE_TYPE_INT, NULL);
        ax_event_key_value_set_mark_as_data(set, "count", NULL, NULL);
    }

    guint id      = 0;
    GError* error = NULL;
    if (!ax_event_handler_declare(events, set, FALSE, &id, NULL, NULL, &error)) {
        syslog(LOG_ERR, "Could not declare the event: %s", error->message);
        exit(EXIT_FAILURE);
    }
    ax_event_key_value_set_free(set);
    return id;
}

// The two events: the same state, without and with the details.
typedef struct {
    guint rule;     // "Object present": on/off only, for camera rules
    guint details;  // "Object present: details": with the object and count
} EventIds;

static EventIds declare_events(AXEventHandler* events) {
    EventIds ids = {declare(events, "ObjectPresentRule", "Object present", FALSE),
                    declare(events, "ObjectPresent", "Object present: details", TRUE)};
    return ids;
}

static void send_one(AXEventHandler* events, guint id, AXEventKeyValueSet* set) {
    AXEvent* event = ax_event_new2(set, NULL);
    GError* error  = NULL;
    if (!ax_event_handler_send_event(events, id, event, &error)) {
        syslog(LOG_WARNING, "Could not send the event: %s", error->message);
        g_error_free(error);
    }
    ax_event_free(event);
}

static void send_event(AXEventHandler* events, EventIds ids, gboolean active, const char* object,
                       gint count) {
    AXEventKeyValueSet* set = ax_event_key_value_set_new();
    ax_event_key_value_set_add_key_value(set, "active", NULL, &active, AX_VALUE_TYPE_BOOL, NULL);
    send_one(events, ids.rule, set);
    ax_event_key_value_set_add_key_value(set, "object", NULL, object, AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_add_key_value(set, "count", NULL, &count, AX_VALUE_TYPE_INT, NULL);
    send_one(events, ids.details, set);
    ax_event_key_value_set_free(set);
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
    size_t num_labels = 0;
    gchar** labels    = load_labels(&num_labels);

    // NEW: events and settings.
    AXEventHandler* events = ax_event_handler_new();
    EventIds event_ids     = declare_events(events);
    Settings config;
    watch_settings(params, &config);
    gboolean present    = FALSE;
    gboolean announced  = FALSE;
    double last_seen_ms = 0;
    syslog(LOG_INFO, "Watching for %s (at least %u, %.0f%% sure, held %u s)", config.object,
           config.min_count, config.min_confidence * 100, config.hold_seconds);

    // 1. Load the model, exactly as in lesson 2.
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
    if (num_outputs != NUM_OUTPUTS) {
        syslog(LOG_ERR, "Expected %d model outputs, got %zu", NUM_OUTPUTS, num_outputs);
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

    size_t size = 0;
    float* out[NUM_OUTPUTS];
    for (int i = 0; i < NUM_OUTPUTS; i++) {
        out[i] = map_tensor(outputs[i], PROT_READ, &size);
    }
    const larodTensorDims* score_dims = larodGetTensorDims(outputs[OUT_SCORES], &error);
    size_t max_detections = score_dims ? score_dims->dims[score_dims->len - 1] : 10;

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
        double inference_ms = now_ms() - start;

        // Let GLib do what is waiting, such as calling on_setting(). NEW:
        // axevent works through GLib too: finishing the event declaration.
        while (g_main_context_iteration(NULL, FALSE)) {
        }

        // NEW: count the objects of the chosen type in this frame.
        size_t count   = MIN((size_t)out[OUT_COUNT][0], max_detections);
        gint matching  = 0;
        float best     = 0;
        for (size_t i = 0; i < count; i++) {
            size_t cls = (size_t)out[OUT_CLASSES][i];
            if (cls < num_labels && g_strcmp0(labels[cls], config.object) == 0 &&
                out[OUT_SCORES][i] >= config.min_confidence) {
                matching++;
                best = MAX(best, out[OUT_SCORES][i]);
            }
        }

        // NEW: switch the event on at once, and off only after HoldSeconds
        // without a sighting.
        double now = now_ms();
        if ((unsigned)matching >= config.min_count) {
            last_seen_ms = now;
            if (!present) {
                present = TRUE;
                send_event(events, event_ids, TRUE, config.object, matching);
                syslog(LOG_INFO, "%d %s in view (best %.0f%%): event ON", matching, config.object,
                       best * 100);
            }
        } else if (present && now - last_seen_ms > config.hold_seconds * 1000.0) {
            present = FALSE;
            send_event(events, event_ids, FALSE, config.object, matching);
            syslog(LOG_INFO, "No %s for %u s: event OFF", config.object, config.hold_seconds);
        }

        if (now - last_log >= 1000) {
            last_log = now;
            // Tell the camera the starting state once the declaration is in place.
            if (!announced) {
                announced = TRUE;
                send_event(events, event_ids, present, config.object, matching);
            }
            syslog(LOG_DEBUG, "[%.1f ms] %d %s", inference_ms, matching, config.object);
        }
    }

    if (present) {
        send_event(events, event_ids, FALSE, config.object, 0);
    }
    // The main loop sends the events, so give it a turn for this last one.
    while (g_main_context_iteration(NULL, FALSE)) {
    }
    // The events are not undeclared here, nor the handler freed: with the main
    // loop stopped, those calls wait 2 seconds for each event. The camera
    // removes the events when the app is gone.
    g_free(config.object);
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
