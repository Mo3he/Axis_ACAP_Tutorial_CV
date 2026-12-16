---
title: Computer vision
---

## What you'll build

Five small apps, each one step further than the last:

1. **Frames.** Read live video in your app and measure brightness and motion, with no AI at all.
2. **Classify.** Run a neural network on the camera's AI accelerator and name what's in the picture.
3. **Detect.** Find each object in view, what it is and where it is.
4. **Act.** Turn detections into a camera event, so the camera's own rules can record, publish MQTT or show text.
5. **Train.** Train a YOLOv5 detector on your own pictures, on your own computer, and run it on the camera.

## Before you start

Do [Foundations lessons](https://axis.mohome.net/Axis_ACAP_Tutorials/) 0 to 3 first (lesson 5, debugging, and lesson 6, coding with an AI assistant, are recommended too). This track uses the same computer setup, `build.sh`, `cam.sh` and `camera.env`, and builds on settings and events. You don't need to know anything about AI or computer vision: each lesson explains the ideas as they come up.

## Try it first

Every lesson in this track is also published as a **signed, ready-to-install package** on the [releases page](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/releases). Install one from the camera's web interface (**Apps -> Add app**) to see what the lesson does before you build it yourself. Signed packages install on AXIS OS 12 and 13 without Developer Mode. Before you install your own build of the same lesson, remove the signed one (**Apps -> (app menu) -> Delete**): the two have different vendor IDs, and the camera won't replace one with the other (`Error: 27`).

## Which camera?

The lessons run AI models on the camera's **DLPU** (deep learning processing unit), an accelerator built into the camera's chip. `cam.sh info` shows your camera's chip, as `Soc`; so does its datasheet.

| Chip | AI accelerator | Lesson 2's classifier, per frame |
| --- | --- | --- |
| ARTPEC-9 | DLPU | About 3 ms |
| ARTPEC-8 | DLPU | About 10 ms, slower when other AI apps share the DLPU |
| Ambarella CV25 and CV75 | CVFlow | Its accelerator needs models in another format, so the apps fall back to the much slower CPU |
| ARTPEC-7 and older | None | The apps fall back to the much slower CPU |

> [!NOTE]
> Built-in analytics such as AXIS Object Analytics use the same DLPU. If your app is slower than the numbers in a lesson, that's a likely reason.

## The models

The lessons use small, well-known models from the [Coral model zoo](https://coral.ai/models/), already converted for the camera: MobileNetV2 to classify and SSD MobileNet v2 to detect. They are trained on public datasets (ImageNet and COCO) and are released under the Apache 2.0 license. Each of lessons 2 to 4 downloads its model in its `Dockerfile` and checks its SHA-256, so the build always uses the same file.

Lesson 5 trains [YOLOv5](https://github.com/ultralytics/yolov5) with Axis's patch for its accelerators, starting from Axis's COCO checkpoints. YOLOv5, the patch and models trained with them are licensed under the AGPL-3.0.
