---
title: Train your own detector
summary: Train a YOLOv5 object detector on your own pictures, on your own computer, and run it on the camera's AI accelerator. Start with a ready-made hard hat dataset.
time: 2 to 4 hours, mostly waiting for training
needs: Lesson 3
code: yes
---

# Lesson 5: Train your own detector

## What you'll learn

- What **training** a detector means, and why you start from a model that's already trained
- How to train **YOLOv5** for an ARTPEC-8 or ARTPEC-9 camera, in a container on your own computer
- How to read the training results: **precision**, **recall** and **mAP**
- How to make a dataset from your own camera's pictures
- How an app reads YOLOv5's raw output: **dequantize**, **filter** and **NMS**

## The idea

Lesson 3's detector knows 80 everyday things. To find something else, such as a hard hat, a forklift or your cat, you **train** a model on pictures of it, with a box drawn around each one.

Training from nothing needs huge datasets and days on a GPU. Instead you start from a model that has already learned to see shapes, edges and objects in general, and teach it your few classes. That's called **transfer learning**, and it works with a few hundred pictures and a laptop.

![Pictures with boxes go to training with YOLOv5 on your computer, then export to an 8-bit TFLite file, which the app runs on the camera's DLPU](images/steps.webp)

### Why YOLOv5, and why per chip

**YOLOv5** is a popular, well-documented family of detectors. Axis has tested it on its accelerators and provides:

- a small **patch** for the YOLOv5 code, one per chip. Both switch the activation to `ReLU6` (a function that caps values at 6), which the DLPU runs fast. The ARTPEC-9 patch also uses a 5x5 first layer; the ARTPEC-8 patch instead rounds every layer's width to a multiple of 12.
- **checkpoints**: YOLOv5 models already trained on the COCO dataset with that patch, one per chip. These are the starting point for your training.

So a model is trained for one chip. The app in this lesson carries one model for each, and picks the right one on the camera.

### 8 bits

The DLPU calculates with 8-bit integers, not the decimal numbers training uses. **Exporting** the model converts it, and records how to turn each 8-bit value back into a real number: `real = (byte - zero_point) * scale`. The **zero point** is the 8-bit value that stands for 0.0, and the **scale** is the size of one 8-bit step. ARTPEC-8 needs one scale per tensor (`--per-tensor`), ARTPEC-9 can have one per channel, which is a little more accurate.

### The files

```tree
05-train/
├── train/                    the training kit, runs in a container
│   ├── train.sh              ./train.sh sample | prepare | train | export
│   ├── Dockerfile            Python, PyTorch, TensorFlow and YOLOv5 (CPU only)
│   ├── steps.sh              what each train.sh step runs, inside the container
│   ├── sample_data.py        downloads the hard hat sample
│   ├── prepare_data.py       turns your own labeled pictures into a dataset
│   ├── data/                 (built) the dataset
│   ├── runs/                 (built) training results, per chip
│   └── out/                  (built) the exported model files
├── app/
│   ├── main.c                the detector app: YOLOv5 output parsing
│   └── model/                artpec8/9.tflite, their .txt scales, labels.txt, YOLOv5_LICENSE.txt
├── build.sh
└── Dockerfile
```

`app/model/` already holds models trained on the sample, so you can build and run the app first, and train later.

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/05-train
./build.sh
cam.sh install build/CV_5_YOLO_1_0_3_aarch64.eap
cam.sh start cv_yolo
cam.sh follow cv_yolo
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/05-train
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/CV_5_YOLO_1_0_3_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=cv_yolo"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i cv_yolo
```
<!-- /tabs -->

## What you should see

The app logs this:

```text
cv_yolo[190013]: Using larod device axis-a8-dlpu-tflite with model/artpec8.tflite
cv_yolo[190013]: Loading model (the first load on a camera can take a minute)
cv_yolo[190013]: Model loaded in 967 ms
cv_yolo[190013]: Model input 416x416 RGB
cv_yolo[190013]: Output: 10647 candidates x (5 + 2 classes), scale 0.00524339, zero point 2
cv_yolo[190013]: Frames: 416x416 NV12, row pitch 416
cv_yolo[190013]: [26.0 ms] 0 objects: none above the minimum confidence
```

The sample model knows two classes: `hardhat`, and `no-hardhat` (a head without one). A person walking into view should show up as `no-hardhat`, and with a helmet on, as `hardhat`. If nobody is in view, the app logs `0 objects`, as above. On our ARTPEC-8 camera a frame took about 25 ms. The time depends on the chip, and on other AI apps that share the accelerator.

## Train it yourself

The training kit runs in a container, like the build, so it works the same on Windows, Linux and macOS. It uses the processor, not a graphics card. On a recent laptop, training the sample takes about 20 to 30 minutes per chip; an older laptop may need an hour or more.

> [!IMPORTANT]
> Give Docker or Podman enough of your computer: **8 GB of memory or more**, and as many CPUs as you can spare. On Linux they use the whole computer already. Otherwise:
>
> - **macOS, Docker Desktop:** **Settings -> Resources**.
> - **macOS, Podman:** `podman machine stop`, then `podman machine set --cpus 8 --memory 12288` and `podman machine start`.
> - **Windows** (Docker Desktop or Podman, both in WSL 2): WSL decides. Create or edit `%UserProfile%\.wslconfig` with these two lines, then run `wsl --shutdown` in PowerShell and start Ubuntu again:
>
>   ```ini
>   [wsl2]
>   memory=12GB
>   ```

### Get the sample data

The first time you run `train.sh`, it builds the training image: it downloads about 3 GB, and takes from a few minutes to half an hour depending on your connection.

```sh
cd train
./train.sh sample
```

```text
Downloading the sample dataset (115 MB)...
480 training and 120 validation pictures in data/
Objects: hardhat 1422, no-hardhat 275
```

The sample is a random 600 of the 2001 pictures in the held-back test split of the [Hard Hats dataset](https://universe.roboflow.com/roboflow-universe-projects/hard-hats-fhbh5) by Roboflow Universe Projects, under CC BY 4.0. Each picture in `data/images/` has a label file in `data/labels/` with one line per object:

```text
0 0.358203 0.360547 0.132031 0.239844
```

That's the class (0 is `hardhat`), then the box's center x and y, its width and its height, all as fractions of the picture.

### Train

Use `artpec9` or `artpec8`, whichever your camera has. `cam.sh info` shows it, on the `Properties.System.Soc` line:

```text
Properties.System.Soc=Axis Artpec-8
```

```sh
./train.sh train artpec9
```

```text
activation: nn.ReLU6()
Transferred 342/349 items from runs/yolov5n_artpec9_coco.pt
      Epoch    GPU_mem   box_loss   obj_loss   cls_loss  Instances       Size
       0/29         0G     0.1181     0.0239    0.02539         69        416: 100%|██████████| 30/30 [00:30<00:00]
                 Class     Images  Instances          P          R      mAP50   mAP50-95
                   all        120        323    0.00290       0.33    0.00352   0.000889
...
      29/29         0G    0.04438    0.01949   0.002585         71        416: 100%|██████████| 30/30 [00:36<00:00]
                   all        120        323      0.866      0.805      0.863      0.388
               hardhat        120        271      0.858      0.803      0.857      0.398
            no-hardhat        120         52      0.875      0.807      0.869      0.378
```

- `activation: nn.ReLU6()` confirms the Axis patch is in use.
- `Transferred 342/349 items` is the transfer learning: everything but the last layer, which is new because your classes are new, comes from Axis's COCO model.
- An **epoch** is one pass over all the training pictures. After each one, the model is tested on the validation pictures, which it never trains on.
- The **losses** are how wrong the model still is about boxes (`box_loss`), about whether something is there at all (`obj_loss`) and about which class it is (`cls_loss`). They should go down.

How to read the results:

| Column | Means | Here |
| --- | --- | --- |
| **P**, precision | Of the boxes the model drew, how many were right | 87% |
| **R**, recall | Of the real objects, how many it found | 81% |
| **mAP50** | One number for both, over all confidence levels; a box counts if it overlaps the real one by at least half | 0.86 |
| **mAP50-95** | The same, but stricter about how exactly the box fits | 0.39 |

The best version of the model is saved as `runs/artpec9/weights/best.pt`. `EPOCHS`, `IMG_SIZE`, `BATCH` and `MODEL` change the defaults (30, 416, 16 and `yolov5n`), for example `EPOCHS=60 ./train.sh train artpec9`.

### Export

```sh
./train.sh export artpec9
```

```text
Input [1, 416, 416, 3] uint8, output [1, 10647, 7] uint8
Wrote out/artpec9.tflite, out/artpec9.txt (scale 0.00760545, zero point 1) and out/labels.txt (2 classes)
```

Copy the files into the app, then build and install it as in *Build, install and run*:

```sh
cp out/* ../app/model/
cd ..
./build.sh
```

The app picks `artpec9.tflite` or `artpec8.tflite` by the camera's chip, so `app/model/` can hold both.

## Use your own pictures

A good dataset matters more than anything else. Some rules of thumb:

- **At least 100 to 200 pictures per class**, from the camera that will run the model, or one like it.
- **Variety**: different times of day, distances, angles and backgrounds. The model learns what you show it, and nothing else.
- **Some pictures with none of your objects.** They teach the model what *not* to detect.
- **Box every object** in every picture, tightly. A missed object teaches the model to ignore it.

Go to the `train/` folder (`cd train` from `05-train`) and run everything in this section there.

### Take pictures with the camera

`image.cgi` returns a snapshot of the whole, wide view. The app only sees the square in the middle (it asks for a square picture, and most cameras crop the sides; [lesson 3](../03-detect/README.md) explains the exception), so place your objects near the middle when you take pictures. This takes one every 5 seconds, 200 times:

```sh
mkdir -p raw
for i in $(seq 1 200); do
  curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
    "http://$CAM/axis-cgi/jpg/image.cgi" -o "raw/pic-$i.jpg"
  sleep 5
done
```

Move things around, change the light and walk through the scene while it runs.

### Draw the boxes

[makesense.ai](https://www.makesense.ai/) is a free labeling tool that runs in your browser; the pictures stay on your computer.

1. Click **Get Started**, drop in the pictures from `raw/`, and choose **Object Detection**.
2. Create your labels, in a fixed order, such as `forklift` and `pallet`.
3. Draw a box around every object in every picture, and pick its label.
4. Choose **Actions -> Export Annotations**, and the **YOLO** format. You get a zip file with one `.txt` file per picture.

Unzip the `.txt` files into `raw/`, next to the pictures, and write the labels, in the same order, into `raw/classes.txt`:

```text
forklift
pallet
```

### Prepare, train and export

```sh
mv data data-sample          # keep the sample for later
./train.sh prepare
./train.sh train artpec9
./train.sh export artpec9
```

`prepare` puts one picture in five aside for validation, and keeps pictures without boxes as "nothing here" examples. It prints how many pictures and objects it found, for example:

```text
160 training and 40 validation pictures in data/
Objects: forklift 212, pallet 388
```

If you have both kinds of camera, also train and export for the other chip (`./train.sh train artpec8` and `./train.sh export artpec8`): `out/` keeps the files for both.

Then replace the sample models in the app with yours. Remove **both** chips' sample models first: a leftover `artpec8.tflite` would otherwise run on an ARTPEC-8 camera with your new labels, and give nonsense without any error.

```sh
rm -f ../app/model/artpec8.* ../app/model/artpec9.*
cp out/* ../app/model/
cd ..
./build.sh
```

Then install the new package as in *Build, install and run*.

## What train.sh does, and how to do it without it

You can skip this section if you only want to train a model. `train.sh` is a short script that saves typing. It does two things, and you can do both yourself.

**1. It builds the training image** from [`train/Dockerfile`](train/Dockerfile). The first build downloads about 3 GB; later builds reuse it and take seconds. In the `train/` folder:

```sh
docker build --tag acap-tutorial-yolov5-train .
```

The image is a Python 3.11 system with the CPU versions of PyTorch (for training) and TensorFlow (for the 8-bit export), YOLOv5 at the exact version Axis tested, and Axis's two patches for the chips, next to it in `/opt`. It also holds the three helper files: [`steps.sh`](train/steps.sh), [`sample_data.py`](train/sample_data.py) and [`prepare_data.py`](train/prepare_data.py).

**2. It runs one step in a container** from that image, for example `./train.sh train artpec9` runs:

```sh
docker run --rm --shm-size=2g -v "$PWD:/work" -e HOME=/tmp \
  acap-tutorial-yolov5-train train artpec9
```

| Part | Why |
| --- | --- |
| `--rm` | Delete the container when the step ends; the results are in your folder. |
| `--shm-size=2g` | PyTorch passes pictures between its helper processes through shared memory; the default 64 MB is too small. |
| `-v "$PWD:/work"` | Your `train/` folder appears as `/work` in the container, so `data/`, `runs/` and `out/` end up on your computer. |
| `-e HOME=/tmp` | Gives the tools a writable home folder for their caches. |
| `train artpec9` | The step to run: the image starts `steps.sh` with these words. |

`EPOCHS`, `IMG_SIZE`, `BATCH`, `MODEL` and `SAMPLE_SIZE` are passed with `-e` too, such as `-e EPOCHS=60`. With Podman, write `podman` instead of `docker`. With Docker on Linux, also add `--user "$(id -u):$(id -g)"`, or the files are owned by root.

### Each step by hand

[`steps.sh`](train/steps.sh) is what runs inside the container. To type its commands yourself, start a shell in the container instead of a step:

```sh
docker run --rm -it --shm-size=2g -v "$PWD:/work" -e HOME=/tmp \
  --entrypoint bash acap-tutorial-yolov5-train
```

Then, at the container's prompt, for an ARTPEC-9 camera:

```sh
# sample: download the hard hat pictures into data/ (prepare: python /opt/prepare_data.py raw data)
python /opt/sample_data.py data

# A copy of YOLOv5 with the ARTPEC-9 patch applied
cp -r /opt/yolov5 /tmp/yolov5-artpec9
git -C /tmp/yolov5-artpec9 apply /opt/yolov5_artpec9.patch

# train: start from Axis's COCO checkpoint for this chip
mkdir -p runs
curl -fsSL -o runs/yolov5n_artpec9_coco.pt \
  https://acap-ml-models.s3.amazonaws.com/yolov5/yolov5n_artpec9_coco_640.pt
python /tmp/yolov5-artpec9/train.py --data data/dataset.yaml \
  --weights runs/yolov5n_artpec9_coco.pt --cfg /tmp/yolov5-artpec9/models/yolov5n.yaml \
  --img 416 --epochs 30 --batch-size 16 --project runs --name artpec9 --exist-ok --workers 2

# export: an 8-bit TensorFlow Lite model
python /tmp/yolov5-artpec9/export.py --weights runs/artpec9/weights/best.pt \
  --include tflite --int8 --img 416 --data data/dataset.yaml
mkdir -p out
cp runs/artpec9/weights/best-int8.tflite out/artpec9.tflite

# The output's scale and zero point, and the class names, for the app
python -c 'import tensorflow as tf; i = tf.lite.Interpreter(model_path="out/artpec9.tflite"); print(*i.get_output_details()[0]["quantization"])' > out/artpec9.txt
python -c 'import yaml; n = yaml.safe_load(open("data/dataset.yaml"))["names"]; print(*(n.values() if isinstance(n, dict) else n), sep="\n")' > out/labels.txt
```

For an ARTPEC-8 camera, write `artpec8` everywhere instead, and add `--per-tensor` to the `export.py` line: its DLPU needs one quantization scale for the whole tensor.

- **`sample_data.py`** downloads one file with 2001 labeled hard hat pictures, picks `SAMPLE_SIZE` of them at random (600 by default), writes the pictures to `data/images/`, their boxes to `data/labels/`, and `data/dataset.yaml`, which tells YOLOv5 where everything is and what the classes are called. One picture in five goes to validation.
- **`prepare_data.py`** does the same with your pictures, boxes and `classes.txt` from `raw/`.
- **`train.py`** and **`export.py`** are YOLOv5's own; `python /tmp/yolov5-artpec9/train.py --help` lists every option.

## How the code works

Open [`app/main.c`](app/main.c). Frames, preprocessing and the model are as in lesson 3. The new part is the output.

### 1. One big table

YOLOv5 doesn't sort out its answers. For a 416x416 picture it always returns **10647 candidates**, each a row of `5 + classes` bytes:

| Bytes | Meaning |
| --- | --- |
| `x`, `y`, `w`, `h` | the box's center and size, as fractions of the picture |
| `objectness` | how sure it is that *something* is there |
| one per class | how sure it is that it's that class |

### 2. Dequantize

```c
#define VALUE(byte) (((int)(byte) - zero_point) * scale)
```

The bytes become real numbers with the export's scale and zero point, which the app reads at startup from `model/artpec9.txt` or `model/artpec8.txt`, whichever model it picked.

### 3. Filter

```c
float objectness = VALUE(row[4]);
if (objectness < threshold) {
    continue;  // most rows are empty background: skip them early
}
...
float score = objectness * best;  // how sure, of this class
```

Most candidates are background with a tiny objectness, so checking it first skips almost all of the table quickly. A candidate's score is its objectness times its best class score; `MinConfidence` (40% by default) is the cut-off.

### 4. Non-maximum suppression (NMS)

Several neighboring candidates usually find the same object. **NMS** keeps the best one:

```c
qsort(found, count, sizeof(*found), by_score);       // best first
...
duplicate = found[k].cls == found[i].cls && iou(&found[k], &found[i]) > IOU_THRESHOLD;
```

Going from best to worst, a box is dropped when it overlaps one already kept, of the same class, by more than 45%. The overlap measure is **IoU**, intersection over union: the shared area divided by the combined area.

## Try it yourself

1. **A safety alarm.** Combine this app with lesson 4: send an event while a `no-hardhat` is in view.
2. **Bigger model.** Train with `MODEL=yolov5s ./train.sh train artpec9`, then export as usual. It's more accurate and slower; compare the times on the camera.
3. **Smaller pictures.** Train and export with `IMG_SIZE=320`: `IMG_SIZE=320 ./train.sh train artpec9`, then `IMG_SIZE=320 ./train.sh export artpec9`. Export needs it too, or it uses the default, 416. How much faster is the app, and how much lower is mAP?
4. **More epochs.** Train for 60 epochs. Does mAP keep rising, or level off?

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
How does lessons/05-train/app/main.c decode the YOLOv5 output? What does each row of the output contain?
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/05-train, send a stateful event called NoHardhat while a no-hardhat is in view, the way lessons/04-act sends its event. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- `axevent` is added to `PKGS` in the `Makefile`, and the frame loop calls `g_main_context_iteration()`, as in lesson 4. Without it, the event is never declared.
- The event has a hold time, like lesson 4's `HoldSeconds`. Assistants often leave it out, so a single missed detection switched the event off and the next one on again, and rules would flicker. Ask for a hold time.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The NoHardhat event doesn't appear in the rule editor. Here is the log since the app started:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot's app ran on the camera and the NoHardhat event appeared in the camera's event list, apart from the missing hold time above.

## If something goes wrong

<details>
<summary>Training stops with <code>No space left on device</code> or <code>Bus error</code></summary>

The training's helper processes ran out of shared memory. `train.sh` gives the container 2 GB (`--shm-size=2g`); if you run the container yourself, add that option.

</details>

<details>
<summary>Training is killed, or the computer slows to a crawl</summary>

The container ran out of memory. Give Docker or Podman more (see *Train it yourself*), or train with `BATCH=8`.

</details>

<details>
<summary><code>statfs ...: no such file or directory</code> with Podman on macOS</summary>

Podman's virtual machine can only reach folders in your home folder. Keep the tutorial code somewhere under `/Users/<you>`.

</details>

<details>
<summary><code>The model's output doesn't match ... labels</code></summary>

`labels.txt` must list exactly the classes the model was trained on. Copy all of `out/` into `app/model/` together, after the same export.

</details>

<details>
<summary><code>No model in app/model/ for this camera's AI accelerator</code></summary>

There's no model in the package at all. Export one with `./train.sh export artpec8` or `artpec9`, copy it in, and build again.

</details>

<details>
<summary>The log says <code>Using larod device cpu-tflite with model/artpec9.tflite</code> on an ARTPEC-8 camera (or the other way round)</summary>

The package has a model for the other chip only. The app still runs, with that model on the CPU, but much more slowly. Train and export for this camera's chip too (`./train.sh train artpec8`, then `./train.sh export artpec8`), copy the files in, and build again. On cameras without either DLPU, such as ARTPEC-7 or Ambarella models, this line is expected.

</details>

<details>
<summary>The model finds nothing on the camera, but did well in training</summary>

The camera's view looks different from the training pictures: other angles, distances or light. Add pictures from this camera to the dataset and train again. Also try a lower `MinConfidence`.

</details>

## Licenses

YOLOv5 and the Axis patch are licensed under the **AGPL-3.0**, and Ultralytics, YOLOv5's maker, states that models trained with it are covered by the AGPL-3.0 too. The models in `app/model/` and in this lesson's signed package include that license as `model/YOLOv5_LICENSE.txt`. If you ship a product with a YOLOv5 model, read the [YOLOv5 license](https://github.com/ultralytics/yolov5/blob/master/LICENSE) first. The app code itself is BSD 3-Clause like the rest of this tutorial.

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`object-detection-yolov5`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/object-detection-yolov5): a YOLOv5 detector on ARTPEC-8 and ARTPEC-9.
- [Run YOLOv5 on ARTPEC-8 and ARTPEC-9](https://github.com/AxisCommunications/axis-model-zoo/blob/main/docs/yolov5.md), in the Axis model zoo: training and exporting YOLOv5 for the cameras.

## Next

You've gone from reading frames to running a model you trained yourself. From here, the [Overlays track](https://axis.mohome.net/Axis_ACAP_Tutorial_Overlays/) draws your detections on the video, and the [IoT track](https://axis.mohome.net/Axis_ACAP_Tutorial_IoT/) sends them to other systems, such as MQTT and Home Assistant.
