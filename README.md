# ACAP Tutorials: Computer Vision

[![Build](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/actions/workflows/build.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/actions/workflows/build.yml)
[![License](https://img.shields.io/github/license/Mo3he/Axis_ACAP_Tutorial_CV?style=flat)](LICENSE)
[![Super-Linter](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/actions/workflows/super-linter.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/actions/workflows/super-linter.yml)
[![Sponsor](https://img.shields.io/badge/Sponsor%20My%20Work-EA4AAA?style=flat&logo=github&logoColor=white)](https://github.com/sponsors/Mo3he)
[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20A%20Coffee-FFDD00?style=flat&logo=buy-me-a-coffee&logoColor=black)](https://www.buymeacoffee.com/mo3he)

Hands-on tutorials for running AI models on Axis cameras with [ACAP](https://developer.axis.com/acap/). Read video frames, run neural networks on the camera's AI accelerator, detect objects and act on what the camera sees. Every lesson is a small app in C.

**[Read the tutorials](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/)**

-----
> **Disclaimer:** Independent, community-developed tutorials. Not an official
> Axis product and not affiliated with, endorsed by, or supported by Axis
> Communications AB. Use at your own risk.

## Overview

This is the computer vision track of the [ACAP tutorials](https://github.com/Mo3he/Axis_ACAP_Tutorials). Do the Foundations lessons there first: this track uses the same setup, `build.sh`, `cam.sh` and `camera.env`.

| Lesson | You learn to |
| --- | --- |
| [1. Read video frames](lessons/01-frames/README.md) | Get NV12 frames from VDO, read pixels, measure brightness and motion |
| [2. Classify what the camera sees](lessons/02-classify/README.md) | Load a model with larod, run it on the DLPU, turn scores into labels |
| [3. Detect objects](lessons/03-detect/README.md) | Run a detector, read boxes, classes and scores, use larod preprocessing |
| [4. Act on what it sees](lessons/04-act/README.md) | Turn detections into a stateful event for the camera's rules |
| [5. Train your own detector](lessons/05-train/README.md) | Train YOLOv5 on your own pictures in a container, export it for ARTPEC-8 or ARTPEC-9, parse its output |

## Compatibility

| | |
| --- | --- |
| AXIS OS | 12.10 up to 13. AXIS OS 13 needs [Developer Mode](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/) for apps you build yourself. Every lesson also works on AXIS OS 11.11. |
| Cameras | ARTPEC-9 and ARTPEC-8 run the models on their DLPU. Other cameras fall back to the CPU, much slower. |
| Architectures | `aarch64` (default) and `armv7hf` (`ARCH=armv7hf ./build.sh`). Every release includes `armv7hf` packages, but every camera in "Tested on" is `aarch64`. |
| Tested on | AXIS P3288-LV (ARTPEC-9) and AXIS P3265-LVE (ARTPEC-8) with AXIS OS 12.11, AXIS M3098-LV (Ambarella CV75) with AXIS OS 13.0, HTTPS only and Developer Mode, and AXIS P1467-LE (ARTPEC-8) with AXIS OS 11.11. On the CV75 the apps run on the CPU. |
| Your computer | Windows 10/11 (WSL 2), Linux, macOS (Intel and Apple silicon), with Docker or Podman |

## Installation

Set up your computer and camera with [Foundations lesson 0](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/), then build any lesson:

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_CV.git
cd Axis_ACAP_Tutorial_CV/lessons/03-detect
./build.sh
cam.sh install build/CV_3_Detect_1_0_0_aarch64.eap
cam.sh start cv_detect
cam.sh follow cv_detect
```

Signed, ready-to-install packages of every lesson are published on the [releases page](https://github.com/Mo3he/Axis_ACAP_Tutorial_CV/releases).

### With an AI assistant

The repository is set up for VS Code and AI coding assistants such as GitHub Copilot: [`AGENTS.md`](AGENTS.md) tells an assistant how the lessons build and run, `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install and read the log. Every lesson ends with a *Build it with AI* section. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains it all; run `tools/sdk-headers.sh` once in this repository too.

## Configuration

Each lesson app is configured through its settings in the camera's web interface (**Apps -> (app) -> Settings**) or with `cam.sh set`. The lesson pages describe every setting. The tools read the same environment variables as in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials#configuration).

## Ports & security

The lesson apps open **no network ports**. They read video through VDO, run models through larod and send events through the camera's event system. All apps run as the camera's unprivileged app user, in the `video` group, never as root.

## How it works

```text
Axis_ACAP_Tutorial_CV/
├── build-all.sh          maintainers: build every lesson into ./out (releases, CI)
├── lessons/NN-name/      one self-contained app per lesson
│   ├── README.md         the lesson text (also rendered on the website)
│   ├── build.sh          builds this lesson into ./build (identical in every lesson)
│   ├── Dockerfile        builds the app and downloads its model (checked with SHA-256)
│   ├── app/              manifest.json, LICENSE, Makefile, C code
│   └── images/           SVG diagrams and WebP images used by the lesson
├── tools/
│   ├── cam.sh            install, start, stop, logs and settings over VAPIX
│   ├── devtest.sh        installs every lesson on real cameras and checks it works
│   ├── build-site.mjs    builds the website in docs/ from the lesson READMEs
│   └── screenshots.mjs   draws the detector's boxes on a camera snapshot, straight to WebP
├── site/                 website config, start page and styles
└── docs/                 the generated website (served at axis.mohome.net)
```

## Build from source

```sh
lessons/02-classify/build.sh                 # one lesson, into lessons/02-classify/build
./build-all.sh                               # every lesson, both architectures, into ./out
RUNTIME=podman ./build-all.sh                # force Podman
```

### Website

```sh
npm ci
npm run site
```

Commit the regenerated `docs/` together with the change.

### Releases

```sh
VENDOR='<maintainer vendor>' VENDOR_ID=<maintainer vendorId> ./build-all.sh
tools/devtest.sh out 'user:password@camera1' 'https://user:password@camera2'
```

The packages and `out/device-tests.json` go on a draft GitHub release, which the maintainer's signing tools sign and publish. See [CONTRIBUTING.md](CONTRIBUTING.md) to add a lesson.

## Links

- Tutorials website: <https://axis.mohome.net/Axis_ACAP_Tutorial_CV/>
- Foundations: <https://axis.mohome.net/Axis_ACAP_Tutorials/>
- ACAP documentation: <https://developer.axis.com/acap/>
- ACAP Native SDK examples: <https://github.com/AxisCommunications/acap-native-sdk-examples>
- More Axis projects: <https://axis.mohome.net/>
- Axis Communications: <https://www.axis.com/>

## License

The code and text in this repository are licensed under BSD 3-Clause (see [LICENSE](LICENSE)). The models downloaded at build time are Apache-2.0. Lesson 5's YOLOv5 models are AGPL-3.0, like YOLOv5 itself. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
