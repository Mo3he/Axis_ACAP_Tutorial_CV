---
title: Classify what the camera sees
summary: Run a neural network on the camera's AI accelerator and have it name what's in the picture. The four steps every on-camera AI app follows.
time: 45 to 90 minutes
needs: Lesson 1
code: yes
---

# Lesson 2: Classify what the camera sees

## What you'll learn

- What a neural network **model** is, and what "inference" means
- How to load a model on the camera's AI accelerator with **larod**
- How to feed it video frames, including converting YUV to RGB
- How to read the answer: turning a list of numbers into labels

## The idea

A **model** is a trained neural network saved in a file. It takes an input, here a picture, and produces an output, here a score for each of 1000 kinds of things, plus one for "background". Running a model once is called **inference**.

This lesson uses **MobileNetV2**, a small, well-known image classifier trained on the ImageNet photo collection. It knows 1000 categories, from "goldfish" and "keyboard" to "studio couch". It answers one question about the whole picture: *what is this?*

Every on-camera AI app follows the same four steps:

1. **Load** the model on the best AI device the camera has.
2. **Get frames** from VDO, at the size the model expects (224x224).
3. **Convert** each frame to what the model wants (RGB) and run inference.
4. **Read** the scores and turn the highest ones into labels.

### Where the model runs

Axis devices with an **ARTPEC-8** or **ARTPEC-9** chip have a **DLPU** (deep learning processing unit): a part of the chip built only for running neural networks. It's many times faster than the main processor. **larod** is the camera's service for running models; it offers each processor as a "device":

| Device | Where it runs |
| --- | --- |
| `a9-dlpu-tflite` | ARTPEC-9 DLPU |
| `axis-a8-dlpu-tflite` | ARTPEC-8 DLPU |
| `cpu-tflite` | The main processor, on any camera: works everywhere, but slow |

The app tries them in that order and uses the first one the camera has. You saw this list in Foundations lesson 1.

The model file is in **TensorFlow Lite** format (`.tflite`) and **quantized**: its numbers are stored as 8-bit integers instead of 32-bit floats. The DLPUs only run quantized models.

![Video frames go from VDO through a YUV to RGB conversion into the model on the AI accelerator, which returns 1001 scores that the app turns into labels.](images/pipeline.webp)

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/02-classify
./build.sh
cam.sh install build/CV_2_Classify_1_0_4_aarch64.eap
cam.sh start cv_classify
cam.sh follow cv_classify
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/02-classify
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/CV_2_Classify_1_0_4_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=cv_classify"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i cv_classify
```
<!-- /tabs -->

The build downloads the model (about 4 MB) from Google's Coral test data and checks its SHA-256 checksum, so you always get the same file. `build.sh` runs `acap-build`, the tool that packs the app into an `.eap` file, and its `-a` option adds extra files; here, the model and its labels.

## What you should see

```text
cv_classify[3323041]: Using larod device a9-dlpu-tflite
cv_classify[3323041]: Loading model (the first load on a camera can take a minute)
cv_classify[3323041]: Model loaded in 661 ms
cv_classify[3323041]: Model input 224x224 RGB, 1 output
cv_classify[3323041]: [2.7 ms] jigsaw puzzle 72% | dining table, board 13% | quilt, comforter, comfort, puff 3%
cv_classify[3323041]: [2.7 ms] jigsaw puzzle 58% | dining table, board 18% | quilt, comforter, comfort, puff 4%
```

Each line shows how long inference took and the three most likely labels, separated by `|`. One label can have several names, such as `dining table, board`. Here the camera looks at a room with a table and a sofa, and MobileNetV2 is not very sure what it sees: that's typical for a classifier on a whole room. Point the camera at something with a clear subject, like a keyboard, a cup or a car, and watch the answer change.

- **The first model load is slow.** The camera converts the model for its DLPU the first time, which took 17 seconds on our ARTPEC-9 camera, and keeps the result. Later starts take under a second, as in the log above.
- **How fast is it?** Typical times:

  | Chip | Inference |
  | --- | --- |
  | ARTPEC-9 | about 3 ms |
  | ARTPEC-8 | about 10 ms |

> [!IMPORTANT]
> **The AI accelerator is shared.** If another AI app such as AXIS Object Analytics is running, inference can be many times slower: on an ARTPEC-8 camera this app first measured 87 ms, not 10, until that app was stopped. If your timings look slow, check **Apps** for other AI apps.

Don't expect perfect answers: MobileNetV2 only knows ImageNet's 1000 categories, it looks at the whole picture at once, and it never saw your camera's viewpoint during training. Lesson 3 finds *several* things and *where* they are; lesson 5 trains a model on your own pictures.

## How the code works

The app is [`app/main.c`](app/main.c), plus one new resource in the manifest. The four steps from the start are marked in the code.

### 1. Asking for the AI accelerator

The manifest has one new resource:

```json
"deepLearningProcessor": { "enabled": true, "required": false }
```

`enabled` gives the app access to the DLPU, if the camera has one. With `required: false` the app still installs on cameras without one, where it falls back to the CPU; with `true`, installing it on such a camera fails, which is right for an app that's useless without the accelerator.

Now open [`app/main.c`](app/main.c) for the rest.

### 2. Load the model

```c
larodConnect(&conn, &error);
const larodDevice* device = larodGetDevice(conn, "a9-dlpu-tflite", 0, &error);
int model_fd              = open("model/model.tflite", O_RDONLY);
larodModel* model = larodLoadModel(conn, model_fd, device, LAROD_ACCESS_PRIVATE,
                                   "cv_classify", NULL, &error);
```

This block is simplified: it names one device. The real app tries each device in `PREFERRED_DEVICES`, in order, in `pick_device()`. `load_model()` also retries for a while if the DLPU reports `LAROD_ERROR_POWER_NOT_AVAILABLE`: right after the camera starts, the accelerator may not be powered up yet.

### 3. Tensors: the model's inputs and outputs

A **tensor** is a block of numbers with a shape. This model has one input, shaped `[1, 224, 224, 3]` (one picture, 224 rows, 224 columns, 3 colors), and one output, shaped `[1, 1001]` (one score per category, plus "background"). larod allocates them for you, and `map_tensor()` maps them into the app's memory, so the app can write the input and read the output directly:

```c
larodTensor** inputs = larodAllocModelInputs(conn, model, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE,
                                             &num_inputs, NULL, &error);
uint8_t* input_data  = map_tensor(inputs[0], PROT_READ | PROT_WRITE, &input_size);
```

The app reads the input's shape from the model instead of assuming 224x224, so the same code works with other image models.

### 4. Frames in, RGB out

The app asks VDO for frames at the model's input size, so the camera does the scaling. Some cameras only give the sizes in their own list and pick the nearest one: some cameras give 1440x1080. The app then logs `VDO gave 1440x1080 frames; scaling them to 224x224`, and the conversion below scales the picture as it goes. It asks for NV12, the format from lesson 1, because some cameras, including ARTPEC-8, can't deliver RGB at all.

The model wants RGB, so `nv12_to_rgb()` converts each pixel with the standard formulas and writes it straight into the input tensor:

```c
int r = (298 * c + 409 * e + 128) >> 8;
int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
int b = (298 * c + 516 * d + 128) >> 8;
```

`c` is the pixel's brightness (Y) and `d` and `e` are its color (U and V). The model's input rows may also be padded, so the app writes each row at the tensor's own row pitch. When the frame is bigger than the model's input, each output pixel takes the nearest pixel of the frame, which scales it down: simple and fast, if a little rough.

> [!TIP]
> Converting on the main processor is fine for a small 224x224 picture. Lesson 3 shows larod's built-in **preprocessing**, which converts and scales faster, and is what you'll use for bigger images.

### 5. Run inference and read the scores

```c
larodRunJob(conn, job, &error);
```

A **job request** ties the model to its input and output tensors. You create it once and run it for every frame. When `larodRunJob` returns, the output tensor holds one score per category. This model's outputs are quantized too: 0 to 255 stands for 0 to 100%. The app keeps the three highest and looks up their names in `labels.txt`, where line number = category number.

## Try it yourself

1. **Top 5.** Change `TOP_N` to 5.
2. **Only confident answers.** Log a label only when its score is above 50%, and "not sure" otherwise.
3. **Run it on the CPU.** Move `"cpu-tflite"` to the top of `PREFERRED_DEVICES`. How much slower is it? That's the DLPU's advantage.
4. **Watch for one thing.** Log a warning only when "dog" (or another category you can show the camera) is in the top 3.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
In lessons/02-classify/app/main.c, how do the model's uint8 output values become percentages, and where do the labels come from?
```

**Change it.** This is exercise 2 from *Try it yourself*. In **Agent** mode:

```text
In lessons/02-classify, log only the labels in the top results whose score is above 50%, and log "not sure" when none is. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The 50% is compared with the score after it's divided by 255, not with the raw byte.
- The log still shows each label's percentage. Assistants often drop the percentages, a change nobody asked for. Ask it to put them back, or undo that part.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The app only ever logs "not sure", even with a cup right in front of the camera:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot's filter worked. Our camera looks at a living room, where the classifier is rarely above 50% sure, so it logged `not sure` most of the time: that's the model, not a bug.

## If something goes wrong

<details>
<summary><code>Could not load the model</code></summary>

Check that the build added the model (`-a model/model.tflite` in the `Dockerfile`), and that the model is quantized: the DLPUs only run 8-bit models. A float model fails to load on `a9-dlpu-tflite` and `axis-a8-dlpu-tflite`; it only runs on `cpu-tflite`.

</details>

<details>
<summary><code>None of the supported larod devices is available</code></summary>

The camera has none of the devices in `PREFERRED_DEVICES`. Foundations lesson 1 lists the devices your camera has; add the right one, or rely on `cpu-tflite`.

</details>

<details>
<summary><code>Format 'rgb' is not supported</code></summary>

VDO prints this message. You asked it for RGB frames on a camera that can't deliver them. Ask for NV12 and convert, as this lesson does.

</details>

<details>
<summary>Inference is much slower than the table above</summary>

Another app is probably using the AI accelerator, such as AXIS Object Analytics. Stop it to compare, or accept that the DLPU is shared.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`vdo-larod`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/vdo-larod): frames from VDO into a model with larod.

## Next

Classification names the whole picture. In [lesson 3](../03-detect/README.md) the camera finds *every* object and *where* it is.
