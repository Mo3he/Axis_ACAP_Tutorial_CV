---
title: Read video frames
summary: Get raw video frames from the camera with the VDO API, look at the pixels, and measure brightness and motion. Every vision app starts here.
time: 30 to 60 minutes
needs: Foundations lessons 0 to 3
code: yes
---

# Lesson 1: Read video frames

## What you'll learn

- How an app gets video from the camera with **VDO**, the camera's video API
- What a **YUV (NV12)** frame looks like in memory, and why "row pitch" matters
- How to process every frame in a loop, and give each frame back when you're done
- How to measure brightness and motion, a first piece of computer vision

## The idea

The camera's image pipeline already does the hard work: it reads the sensor, fixes exposure and color, and can scale the picture to any size. VDO lets your app tap into that pipeline and ask for its own **stream**: a size, a format and a frame rate. It then hands you one frame at a time, as a block of memory.

This app asks for a small 640x360 stream at 10 frames per second. Once a second it looks at the frame and logs two numbers:

| Number | What it is |
| --- | --- |
| **brightness** | The average pixel value: 0 is black, 255 is white. |
| **motion** | How much the picture changed since the last sample. Above 8, the app adds `<-- something moved`. |

It's simple, but it's real image processing, running on the camera. Lesson 2 replaces the arithmetic with a neural network.

![The camera's image pipeline reads the sensor and scales the picture. VDO gives your app its own 640x360 NV12 stream at 10 frames per second, one frame at a time. The app, cv_frames, measures brightness and motion, gives each buffer back to VDO, and logs the two numbers once a second to the system log.](images/how-it-works.webp)

## Build, install and run

This track builds on the [ACAP Foundations](https://axis.mohome.net/Axis_ACAP_Tutorials/): do lessons 0 to 3 there first (lesson 5, debugging, is recommended too). They set up Docker or Podman, `camera.env` and `cam.sh`, and teach settings and events.

Open a terminal and load your camera settings, so `cam.sh` works:

```sh
. ~/acap/Axis_ACAP_Tutorials/camera.env
```

Every `cam.sh` command prints the `curl` request it sends to the camera's VAPIX API; [Foundations lesson 1](https://axis.mohome.net/Axis_ACAP_Tutorials/01-hello/) lists them all.

Then get this track's code next to the Foundations, in `~/acap`, and build the lesson:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_CV.git
cd Axis_ACAP_Tutorial_CV/lessons/01-frames
./build.sh
cam.sh install build/CV_1_Frames_1_0_1_aarch64.eap
cam.sh start cv_frames
cam.sh follow cv_frames
```

### curl

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_CV.git
cd Axis_ACAP_Tutorial_CV/lessons/01-frames
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/CV_1_Frames_1_0_1_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=cv_frames"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i cv_frames
```
<!-- /tabs -->

## What you should see

```text
cv_frames[3046166]: Stream: 640x360 NV12, row pitch 640 bytes
cv_frames[3046166]: brightness 106.3 / 255   motion   0.0
cv_frames[3046166]: brightness 132.4 / 255   motion  27.0   <-- something moved
cv_frames[3046166]: brightness 133.1 / 255   motion   0.8
cv_frames[3046166]: brightness 133.0 / 255   motion   0.2
```

Wave your hand in front of the camera, or cover the lens, and watch both numbers jump. At the start the numbers can jump while the camera settles its exposure: to the app, that looks like motion too.

## How the code works

The app is [`app/main.c`](app/main.c), plus a few lines in the manifest. It has six parts.

### 1. Permission to read video

Apps run as their own, unprivileged user, which can't read video until the manifest says so. [`app/manifest.json`](app/manifest.json) adds that user to the camera's `video` group:

```json
"resources": {
  "linux": { "user": { "groups": ["video"] } }
}
```

Every app in this track that reads frames has these lines.

Now open [`app/main.c`](app/main.c) for the rest.

### 2. Describe the stream you want

```c
vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
vdo_map_set_string(settings, "subformat", "NV12");
vdo_map_set_pair32u(settings, "resolution", resolution);
vdo_map_set_double(settings, "framerate", FPS);

g_autoptr(VdoStream) stream = vdo_stream_new(settings, NULL, &error);
```

A `VdoMap` is a list of settings. The camera scales the picture to the resolution you ask for, in hardware, so you never have to resize anything yourself.

VDO may adjust your request: some cameras only give the sizes in their own list, and the log then shows another size, such as 1280x720. So read back what you actually got:

```c
unsigned width  = vdo_map_get_uint32(info, "width", WIDTH);
unsigned height = vdo_map_get_uint32(info, "height", HEIGHT);
unsigned pitch  = vdo_map_get_uint32(info, "pitch", width);
```

### 3. What an NV12 frame looks like

NV12 is the format every Axis device with video can deliver. It stores the picture in two parts, one after the other:

| Part | Size | Holds |
| --- | --- | --- |
| **Y plane** | `pitch x height` bytes | Brightness, one byte per pixel: a grayscale picture |
| **UV plane** | `pitch x height / 2` bytes | Color: one U and one V byte, shared by each 2x2 block of pixels |

This app only needs brightness, so it reads the Y plane and ignores the color.

The **pitch** (or stride) is the number of bytes from the start of one row to the start of the next. It's often the same as the width, but the camera may pad rows to a convenient size, so always step through rows with the pitch:

```c
const uint8_t* line = y + (size_t)row * pitch;
```

### 4. The frame loop

```c
while (running) {
    g_autoptr(VdoBuffer) buffer = vdo_stream_get_buffer(stream, &error);
    ...
    const uint8_t* y = vdo_buffer_get_data(buffer);
    ...
    vdo_stream_buffer_unref(stream, &buffer, &error);
}
```

`vdo_stream_get_buffer` waits for the next frame. When you're done with it, `vdo_stream_buffer_unref` gives it back, so VDO can fill it again. VDO only has a few buffers per stream: an app that forgets to give them back stops getting frames.

> [!NOTE]
> This app runs its own loop instead of a GLib main loop, unlike the Foundations lessons. That's normal for vision apps: their work is driven by frames arriving. Lesson 4 shows what to do when such an app also needs GLib, for example to send events.

### 5. Brightness and motion

`measure()` averages the Y plane over a grid of 32x18 blocks. Brightness is the average of all blocks; motion is how much the blocks changed since the last sample. Comparing blocks rather than single pixels means a bit of sensor noise doesn't count as motion.

### 6. When the camera reconfigures video

```c
if (vdo_error_is_expected(&error)) {
    syslog(LOG_INFO, "Video restarted (%s), exiting", error->message);
    return EXIT_SUCCESS;
}
```

When someone changes, for example, the image rotation, the camera restarts its video pipeline and every stream ends with an "expected" error. The app exits cleanly, and because its `runMode` is `respawn`, the camera starts it again with a fresh stream.

## Try it yourself

1. **Faster.** Change `FPS` to `30`, and change the `% (unsigned)FPS` test in the frame loop so the app measures every frame instead of once a second. Does the camera keep up? Compare the timestamps of the log lines, and watch the CPU load with the panel from [Overlays lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorial_Overlays/02-values/).
2. **Smaller.** Ask for 320x180 instead. Do brightness and motion change? Why is smaller often fine for analytics?
3. **Use color.** Read the UV plane too and log the average color. NV12 stores it after the Y plane, at `y + pitch * height`.
4. **A light meter.** Turn brightness into a stateful event "Dark" with the code from Foundations lesson 3, so the camera can switch on a light. (You'll need lesson 4's trick to send events from a frame loop.)

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
Explain how lessons/01-frames/app/main.c computes brightness and motion from an NV12 frame. What is the pitch, and why isn't it always the same as the width?
```

**Change it.** This is exercise 3 from *Try it yourself*. In **Agent** mode:

```text
In lessons/01-frames, also read the UV plane of each NV12 frame and log the average U and V values next to the brightness. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The UV plane starts at `y + pitch * height`, has half as many rows as the picture, and stores U and V in pairs. Each row is `pitch` bytes long, not `width`.
- A gray or white scene gives U and V close to 128. Values near 0 usually mean the code reads from the wrong place.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The app logs U and V values that don't change when I hold something red in front of the camera:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot got the plane math right. On our camera, a mostly white room gave `U 127.0 V 126.8`.

## If something goes wrong

<details>
<summary><code>Could not create the VDO stream</code></summary>

The camera can't deliver the stream you asked for, for example a resolution larger than the sensor or a format it doesn't support. Check the size, and that the app's manifest asks for the `video` group: without it, the app isn't allowed to read video.

</details>

<details>
<summary>The app stops logging after a few frames</summary>

It's probably not giving frames back. Every `vdo_stream_get_buffer` needs a matching `vdo_stream_buffer_unref`.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`vdostream`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/vdostream): reading frames with VDO.

## Next

Your app can see. In [lesson 2](../02-classify/README.md) it learns what it's looking at, with a neural network on the camera's AI accelerator.
