---
title: Detect objects
summary: Find every object in view, what it is and where it is, with a detector on the AI accelerator. Use larod's preprocessing to turn camera frames into model input.
time: 45 to 90 minutes
needs: Lesson 2
code: yes
---

# Lesson 3: Detect objects

## What you'll learn

- What the difference is between **classification** and **object detection**
- How to read a detector's output: boxes, classes, scores and a count
- How to let **larod's preprocessing** convert and scale frames for you
- How to tune a detector with a confidence threshold, while it runs

## The idea

Lesson 2's classifier answered one question about the whole picture: *what is this?* A **detector** answers *what is where?* It returns a list of objects, each with:

- a **class**: what it is, such as `person`, `car` or `dog`
- a **score**: how sure the model is, from 0 to 1
- a **box**: where it is in the picture

This lesson uses **SSD MobileNet v2**, trained on the **COCO** dataset: 80 kinds of everyday objects, including people, vehicles, animals and furniture.

![A camera snapshot with two detections drawn on it: a potted plant at 89% and a vase at 50%, each with its box.](images/detections.webp "What the app saw, drawn on a snapshot. The model only sees the middle square.")

### Four lists, not one

Most detectors need a lot of post-processing to turn raw numbers into boxes. This model includes that step in its last layer, so it returns four ready-made lists:

| Output | Shape | Holds |
| --- | --- | --- |
| boxes | `[1, 10, 4]` | For each object: top, left, bottom, right, from 0.0 to 1.0 |
| classes | `[1, 10]` | For each object: its class number, which is the line in `labels.txt` |
| scores | `[1, 10]` | For each object: how sure the model is |
| count | `[1]` | How many of the 10 entries are valid |

Box coordinates are fractions of the model's picture: `left 0.25` means a quarter of the way across, whatever the resolution.

### Preprocessing by larod

In lesson 2 the app converted YUV to RGB itself, pixel by pixel. larod can do that for you as a **preprocessing model**: instead of a neural network, you "load" a description of the conversion you want, and run it like any other model. It can convert formats, scale and crop, and on some cameras it uses dedicated hardware.

The trick is in the tensors: the preprocessing **output** tensor is the model's **input** tensor. The RGB picture is written once, straight where the model reads it.

![The NV12 frame goes into the preprocessing job, whose RGB output tensor is the detector's input tensor, so the picture is never copied between them.](images/jobs.webp)

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/03-detect
./build.sh
cam.sh install build/CV_3_Detect_1_0_3_aarch64.eap
cam.sh start cv_detect
cam.sh follow cv_detect
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/03-detect
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/CV_3_Detect_1_0_3_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=cv_detect"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i cv_detect
```
<!-- /tabs -->

## What you should see

On our camera, looking into a living room:

```text
cv_detect[3208114]: Model loaded in 1143 ms
cv_detect[3208114]: Model input 300x300 RGB
cv_detect[3208114]: Frames: 300x300 NV12, row pitch 300
cv_detect[3208114]: [12.1 ms] 2 objects: couch 56% at x 0.12-0.67 y 0.28-0.58; book 50% at x 0.76-0.87 y 0.50-0.57
cv_detect[3208114]: [12.2 ms] 3 objects: couch 67% at x 0.12-0.68 y 0.27-0.59; book 50% at x 0.65-0.68 y 0.16-0.21; book 50% at x 0.76-0.87 y 0.50-0.57
```

The time includes preprocessing and inference. Time depends on the chip, and on other AI apps sharing the DLPU (see lesson 2).

Walk into view and you appear as `person`. Leave the log running in this terminal. In a second terminal (load `camera.env` there too), change how sure the model must be:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set cv_detect MinConfidence 30
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.cv_detect.MinConfidence=30
```
<!-- /tabs -->

Lower values show more objects, including more mistakes. Higher values show fewer, more certain ones.

## How the code works

Open [`app/main.c`](app/main.c). Loading the model and the frame loop are the same as in lesson 2.

### 1. YUV frames at the model's size

```c
vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
vdo_map_set_string(settings, "subformat", "NV12");
vdo_map_set_pair32u(settings, "resolution", resolution);   // 300x300
```

The model wants a square picture. When you ask for a square size, the camera keeps the shape of things and **crops** the middle of its wide view, so the model doesn't see the left and right edges. Box coordinates are fractions of that square, not of the full view. Drawing the boxes on a 16:9 snapshot means mapping them back: on a 1920x1080 snapshot, the square is the middle 1080x1080, so `x` becomes `420 + x * 1080` pixels.

Some cameras only give the sizes in their own list, and the `Frames:` line in the log then shows another size, such as `1280x720`. larod squeezes that whole frame into the model's square, so the model sees all of it, and box coordinates are fractions of that frame.

### 2. The preprocessing model

```c
larodMapSetStr(map, "image.input.format", "nv12", &error);
larodMapSetIntArr2(map, "image.input.size", in_w, in_h, &error);
larodMapSetInt(map, "image.input.row-pitch", in_pitch, &error);
larodMapSetStr(map, "image.output.format", "rgb-interleaved", &error);
larodMapSetIntArr2(map, "image.output.size", out_w, out_h, &error);
larodMapSetInt(map, "image.output.row-pitch", out_pitch, &error);

const larodDevice* cpu = larodGetDevice(conn, "cpu-proc", 0, &error);
larodModel* pp = larodLoadModel(conn, -1, cpu, LAROD_ACCESS_PRIVATE, "", map, &error);
```

A `larodMap` describes the conversion. `-1` instead of a file means "no model file, just these settings". `image.output.row-pitch` is the row pitch: the number of bytes from the start of one row of the picture to the start of the next (see lesson 1). `cpu-proc` is available on every camera. If the input and output sizes differed, the same job would also scale the picture.

### 3. Two jobs, chained by their tensors

```c
larodJobRequest* pp_job = larodCreateJobRequest(pp, pp_inputs, ..., pp_outputs, ..., NULL, &error);
larodJobRequest* job    = larodCreateJobRequest(model, pp_outputs, ..., outputs, ..., NULL, &error);
```

For each frame, the app copies the NV12 bytes into `pp_inputs`, runs `pp_job`, then runs `job`.

### 4. Reading the four lists

```c
size_t count = MIN((size_t)out[OUT_COUNT][0], max_detections);
for (size_t i = 0; i < count; i++) {
    float score       = out[OUT_SCORES][i];
    size_t cls        = (size_t)out[OUT_CLASSES][i];
    const float* box  = &out[OUT_BOXES][i * 4];   // top, left, bottom, right
    ...
}
```

Unlike lesson 2's model, this one returns ordinary floating-point numbers: its last layer turns the quantized values back into real scores and coordinates.

`MinConfidence` is a parameter ([Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/)). The app reads it once, at the start, and asks the camera to call `on_min_confidence()` when it changes, so a change takes effect within a second, without a restart:

```c
while (g_main_context_iteration(NULL, FALSE)) {
}
```

The camera's call comes through GLib's main loop. The Foundations apps run that loop, but this app spends its time in its own frame loop, waiting for frames, so after each frame it lets GLib do whatever is waiting. Why not ask the camera for the setting each second, with `ax_parameter_get`? The camera can take a long time to answer right after several settings are saved at once, and the app would look at no frames meanwhile. So the app uses a callback instead.

## Try it yourself

1. **Count people.** Log only `person` detections, and how many there are.
2. **Left or right.** Use the box to say whether each object is in the left or right half of the picture.
3. **Ignore small things.** Skip objects whose box is smaller than 5% of the picture. Box area is `(right - left) * (bottom - top)`.
4. **Let the hardware do it.** On an ARTPEC-9, change `cpu-proc` to `a9-gpu-proc`; on ARTPEC-8, to `axis-a8-gpu-proc`. Does the time change?

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
Explain how lessons/03-detect/app/main.c turns the model's four output tensors into a list of objects with labels and boxes.
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/03-detect, log only the person detections, and how many people there are in each frame. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The app still logs once a second. "In each frame" is about counting, not logging, but assistants often remove the once-a-second limit, and then the app logs ten lines a second. Ask it to keep the limit.
- The timing in milliseconds is still in the log line, so you can compare the speed with the original.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
After the change the log fills up with lines like these. Keep logging once a second:
<paste a few log lines>
```

> [!NOTE]
> **What we saw.** Copilot's person filter was right, but the app logged every frame on the camera, as described above.

## If something goes wrong

<details>
<summary><code>Expected 4 model outputs</code></summary>

The app expects a detector with the four-list output described above. Models without built-in post-processing, such as YOLOv5, return one large tensor instead; lesson 5 shows how to read that.

</details>

<details>
<summary><code>Could not create the preprocessing</code></summary>

The conversion is described wrongly: often the input row pitch is smaller than the width, or the size isn't even. NV12 needs an even width and height.

</details>

<details>
<summary>Nothing is detected</summary>

Lower `MinConfidence`, and check what the camera sees: the model only knows COCO's 80 classes, and small, distant objects are hard for a 300x300 picture.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`object-detection`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/object-detection): an SSD MobileNet object detector.

## Next

The app knows what's in view. In [lesson 4](../04-act/README.md) it does something about it: it sends an event the camera's rules can act on.
