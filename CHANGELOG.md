# Changelog

## Unreleased

- Lessons 1, 3 and 5 say that some cameras give frames in another size than the app asks for, such as 1280x720 instead of 300x300, and what that means for the boxes in lesson 3.
- Lesson 4: the last "off" event of an app that stops now arrives, so a camera rule no longer stays on after the app is gone. The app also stops 4 seconds sooner: it no longer undeclares its events at stop, which waits 2 seconds for each one.
- Lesson 4 (Act 1.0.4): camera rules work with the event. AXIS OS refuses a rule on an event with more than one data field, so **Object present** (new topic `ObjectPresentRule`) now has only `active`. The old event, topic `ObjectPresent`, is now called **Object present: details** and is sent as before, with `object` and `count`: MQTT publication and apps that use it need no change.

## 1.2.4

- Lesson apps in this release: Frames 1.0.1, Classify 1.0.4, Detect 1.0.3, Act 1.0.3, YOLO 1.0.3.
- Lessons 3 to 5: settings changes show within a second. The apps no longer ask the camera for their settings in the frame loop: right after several settings were saved at once, `ax_parameter_get` took a whole minute to answer, and the app looked at no frames meanwhile. Now the camera calls the app when a setting changes (`ax_parameter_register_callback`), and the frame loop lets GLib deliver the call. Lesson 3 explains how, and its note about the first change taking up to a minute is gone.

## 1.2.3

- Lesson apps in this release: Frames 1.0.1, Classify 1.0.4, Detect 1.0.2, Act 1.0.2, YOLO 1.0.2.
- The lesson apps declare AXIS OS 11.11 as their minimum (`compatibleOsVersions`), as the README already said; they declared 12.10.68. AXIS OS before 12.10 ignores the field.
- Lesson 3: a note that the first settings change after the app starts can take up to a minute to show.

## 1.2.2

- Lessons 2 to 5 (2: 1.0.3, 3 to 5: 1.0.1): the package's `LICENSE`, which the camera shows, now also says where the model comes from and has its license: Apache-2.0 for the Coral models in lessons 2 to 4, and AGPL-3.0 for lesson 5's YOLOv5 models, with where their source is and credit for the Hard Hats training data.

## 1.2.1

- Lesson 2 (1.0.2) works on cameras that only give the picture sizes in their own list, such as AXIS OS 11.11: when VDO gives bigger frames than the model's 224x224, the app scales them while converting them to RGB, instead of stopping with `VDO did not give the requested 224x224 frames`.
- The lessons now support AXIS OS 11.11 up to 13, tested on an AXIS P1467-LE (ARTPEC-8) with AXIS OS 11.11.

## AI assistants, December 2026

- Every lesson ends with a new *Build it with AI* section: prompts to understand the app, change it (one of the *Try it yourself* exercises) and debug it, and what to check. Each *change* prompt was run with GitHub Copilot, built, and tested on a camera; the sections say what we saw, including the assistant's mistakes.
- New `AGENTS.md` tells AI assistants how the lessons build and run, where the real APIs are, and to keep changes small. `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install, start and read the log. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains them.

## Documentation updates, final review, December 2026

- Lesson 5 explains the log line you get when the package only has a model for the other chip; the chip table includes Ambarella CV75.
- `cam.sh logs` matches the app name in any case and keeps core dump IDs; the `curl` versions use `grep -i`.

## Documentation updates, December 2026

- Lesson 5 explains what `train.sh` does and shows every step as plain commands, to run without the script. The training image no longer lets YOLOv5 install packages when it starts: it was installing NumPy 2 on every run.
- Tested on AXIS OS 13.0 with an Ambarella CV75 camera: every lesson passes. The CV75 has no AI accelerator device the lessons can use, so on that chip they run on the CPU, whatever the AXIS OS version.
- Lesson 3 shows the `Model input` log line; lesson 4 waits for `event OFF` before setting the confidence back; lesson 5 exports with the same `IMG_SIZE` it trained with, and asks you to place objects near the middle of your pictures.
- Every lesson's `cd` works from a new terminal; `cam.sh install` explains more error codes.

## 1.2.0

- Lesson 5: the own-pictures steps run from the right folder, old sample models are removed before your own are copied in, the Axis YOLOv5 patches are described correctly, and Windows memory settings are covered. On Linux with Docker, training files are owned by you, not root.
- Lesson 2 logs labels separated by `|` and shows one continuous, real run; lessons 1 and 2 explain the `video` group and the DLPU resource in the manifest.
- Lesson 4 sets the object to watch before the first start, so the log matches.

## 1.1.0

- Lesson 5: train a YOLOv5 detector in a container (Docker or Podman, CPU only) with Axis' ARTPEC-8 and ARTPEC-9 patches, on a hard hat sample or your own labeled pictures, and run it with YOLOv5 output parsing (dequantize, filter, NMS).
- Every `cam.sh` command in the lessons has its `curl` request next to it.

## 1.0.0

- Computer vision lessons 1 to 4: read video frames, classify with MobileNetV2, detect objects with SSD MobileNet v2, and turn detections into a stateful camera event.
- Every lesson runs on the ARTPEC-9 and ARTPEC-8 DLPU, with a CPU fallback on other cameras.
- `tools/screenshots.mjs` draws the detector's boxes on a camera snapshot, straight to WebP.
- `tools/devtest.sh` checks every lesson on real cameras before a release.
