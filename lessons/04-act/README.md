---
title: Act on what it sees
summary: Turn detections into a camera event, on while a chosen object is in view, so the camera's own rules can record, publish MQTT, show text or switch a light.
time: 30 to 60 minutes
needs: Lesson 3
code: yes
---

# Lesson 4: Act on what it sees

## What you'll learn

- How to turn many noisy detections into **one clear signal**
- Why a detector needs a **hold time**, and how to choose one
- How to send a **stateful event** from a frame loop, and the GLib detail that makes it work
- How to connect that event to any action with a **rule**, without more code

## The idea

Lesson 3 looked at many frames a second and logged what the model saw. Nobody wants a recording or an alarm per frame. What people want is a simple state: *is there a person in view right now, yes or no?*

This app watches for one kind of object and sends a **stateful event**, **Object present**, that is on while it's in view. You met stateful events in [Foundations lesson 3](https://axis.mohome.net/Axis_ACAP_Tutorials/03-events/). Once the event exists, the camera's rule editor can do anything with it: record video, publish MQTT, call a webhook, show text on the video or switch an output.

The app sends the same state a second time, as **Object present: details**, which also carries what was seen, `object` and `count`, for MQTT and other apps. Camera rules need the first one: AXIS OS lets a rule use only an event with one data field.

Detectors flicker: an object at 52% one frame may be at 48% the next, or hidden behind someone for a moment. So the app switches the event **on at once**, but **off only after** the object has been missing for `HoldSeconds`.

![A timeline: the event switches on as soon as a person is seen, stays on while they are hidden for a moment, and switches off HoldSeconds after they leave. A rule's action runs while the event is on.](images/timeline.webp)

### Settings

| Setting | Default | What it does |
| --- | --- | --- |
| `ObjectType` | `person` | Which object to watch for: any name in `labels.txt`, such as `car`, `dog` or `bicycle` |
| `MinConfidence` | `50` | How sure, in percent, the model must be to count an object |
| `MinCount` | `1` | How many of them must be in view, for "three or more people" |
| `HoldSeconds` | `3` | How long the object must be gone before the event switches off |

The camera tells the app when they change, as in lesson 3, so changes take effect within a second.

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build and install the app, but don't start it yet:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/04-act
./build.sh
cam.sh install build/CV_4_Act_1_0_4_aarch64.eap
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_CV/lessons/04-act
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/CV_4_Act_1_0_4_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
```
<!-- /tabs -->

Choose something your camera can see. I'll use a plant; use anything your camera sees. With the default, `person`, just walk into view later. Then start the app and watch its log:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set cv_act ObjectType 'potted plant'
cam.sh start cv_act
cam.sh follow cv_act
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode 'root.cv_act.ObjectType=potted plant'
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=cv_act"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i cv_act
```
<!-- /tabs -->

The settings exist as soon as the app is installed, so you can set them before its first start. Setting them first means the first log line already shows the object you chose. Changes later take effect within a second, without a restart.

## What you should see

```text
cv_act[517433]: Watching for potted plant (at least 1, 50% sure, held 3 s)
cv_act[517433]: Using larod device axis-a8-dlpu-tflite
cv_act[517433]: Loading model (the first load on a camera can take a minute)
cv_act[517433]: Model loaded in 3211 ms
cv_act[517433]: Model input 300x300 RGB
cv_act[517433]: Frames: 300x300 NV12, row pitch 300
cv_act[517433]: 1 potted plant in view (best 87%): event ON
```

Leave the log running in the first terminal. Now, in a second terminal (load `camera.env` there too), make the plant "disappear" by asking for more certainty than the model has:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set cv_act MinConfidence 95
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.cv_act.MinConfidence=95
```
<!-- /tabs -->

Wait about five seconds, until `cam.sh follow cv_act` (or the `systemlog.cgi` request from above) shows `event OFF`, then set it back:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set cv_act MinConfidence 50
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode root.cv_act.MinConfidence=50
```
<!-- /tabs -->

The log shows both changes:

```text
cv_act[517433]: No potted plant for 3 s: event OFF
cv_act[517433]: 1 potted plant in view (best 89%): event ON
```

With the default `person`, just walk in and out of view.

## Make a rule

The overlay text action needs a text overlay that contains the `#D` code. If you didn't add one in Foundations lesson 3, go to **Video -> Overlays**, add a **Text** overlay, and type `#D` in it.

1. On the camera's web page, go to **System -> Events** and open the **Rules** tab.
2. Click **Add a rule** and name it `Object in view`.
3. Under **Condition**, open **Select a condition** and pick **Object present** (not **Object present: details**) in the **Application** group. Leave **Invert this condition** off.
4. Under **Action**, pick **Use overlay text while the rule is active** and type `Object in view`.
5. Click **Save**, and look at the live view as the object comes and goes.

The steps and screens are the same as in [Foundations lesson 3](https://axis.mohome.net/Axis_ACAP_Tutorials/03-events/), with this app's event as the condition. Try other actions too: **Record video while the rule is active** saves clips of exactly the moments the object was there, and **Send MQTT publish message** tells other systems with your own topic and text.

To send the `object` and `count` to an MQTT broker, publish **Object present: details**: add it as a condition under **System -> MQTT -> MQTT publication**, as in [IoT lesson 1](https://axis.mohome.net/Axis_ACAP_Tutorial_IoT/01-events-mqtt/).

## How the code works

Open [`app/main.c`](app/main.c). The model, preprocessing and frame loop are lesson 3's. The new parts are marked `NEW`.

### 1. Declare the events

```c
ax_event_key_value_set_add_key_value(set, "active", NULL, &off, AX_VALUE_TYPE_BOOL, NULL);
ax_event_key_value_set_mark_as_data(set, "active", NULL, NULL);
if (details) {
    ax_event_key_value_set_add_key_value(set, "object", NULL, "", AX_VALUE_TYPE_STRING, NULL);
    ax_event_key_value_set_mark_as_data(set, "object", NULL, NULL);
    ...
}
ax_event_handler_declare(events, set, FALSE, &id, NULL, NULL, &error);
```

`FALSE` makes an event stateful, and `active` is its state. `declare()` is called twice:

| Topic | Name in the camera | Data fields | For |
| --- | --- | --- | --- |
| `ObjectPresentRule` | **Object present** | `active` | camera rules |
| `ObjectPresent` | **Object present: details** | `active`, `object`, `count` | MQTT and other apps |

A camera rule can only use an event with **one** data field: the field marked with `ax_event_key_value_set_mark_as_data()`. With more, the camera refuses the rule. `send_event()` sends each change to both events.

### 2. Count matching objects

```c
for (size_t i = 0; i < count; i++) {
    size_t cls = (size_t)out[OUT_CLASSES][i];
    if (cls < num_labels && g_strcmp0(labels[cls], config.object) == 0 &&
        out[OUT_SCORES][i] >= config.min_confidence) {
        matching++;
    }
}
```

### 3. On at once, off after the hold time

```c
if (matching >= config.min_count) {
    last_seen_ms = now;
    if (!present) { present = TRUE; send_event(..., TRUE, ...); }
} else if (present && now - last_seen_ms > config.hold_seconds * 1000.0) {
    present = FALSE;
    send_event(..., FALSE, ...);
}
```

The app only sends an event when the state **changes**, not every frame.

### 4. Let GLib do its work

```c
while (g_main_context_iteration(NULL, FALSE)) {
}
```

The event library does its work, including finishing the declaration, through GLib's **main loop**, like the settings callbacks in lesson 3. The Foundations apps ran that loop, `g_main_loop_run()`, so it just happened. This app spends its time in its own frame loop instead, so after each frame it lets GLib handle anything that's waiting (`FALSE` means don't wait: return at once if nothing is pending). Without these two lines the declaration never completes, the event never appears in the rule editor, and there is no error message to tell you why.

> [!TIP]
> Any app with its own loop, not just this one, needs this if it uses events, parameter callbacks or other GLib-based APIs.

## Try it yourself

1. **A crowd alarm.** Set `ObjectType` to `person` and `MinCount` to `3`. Make a rule that records video while the event is on.
2. **Only in one part of the picture.** Count an object only if the middle of its box is in the left half. Add the side as a setting.
3. **Several objects.** Let `ObjectType` take a list such as `cat,dog`, and count both.
4. **How long was it there?** When the event switches off, log how long it was on.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
In lessons/04-act/app/main.c, how does HoldSeconds stop the event from flickering on and off when the object is hidden for a moment?
```

**Change it.** This is exercise 4 from *Try it yourself*. In **Agent** mode:

```text
In lessons/04-act, when the event switches off, log how long it was on, in seconds. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The time includes `HoldSeconds`, because the event stays on that long after the object leaves. Decide whether that's what you want to log.
- If the app stops while the event is on, the time is logged then too.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The logged time is always 0 seconds:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot's change was small and correct. With `ObjectType` set to `couch` and then to `giraffe`, it logged `No giraffe for 3 s: event OFF after 43.5 s`.

## If something goes wrong

<details>
<summary>The event isn't in the rule editor</summary>

Make sure the app is running and has logged `Model loaded`: the declaration disappears when the app stops. Reload the rule editor page. If you changed the frame loop, check that `g_main_context_iteration` is still called.

</details>

<details>
<summary><code>Something went wrong</code> when you save the rule</summary>

The condition is **Object present: details**. AXIS OS lets a rule use only an event with one data field, and that one has more. Choose **Object present** instead.

</details>

<details>
<summary>The event switches on and off all the time</summary>

The object is near `MinConfidence`. Raise `HoldSeconds`, or lower `MinConfidence` a little.

</details>

<details>
<summary>It never switches on</summary>

Check the spelling of `ObjectType` against `labels.txt`: it must match exactly, such as `potted plant`, `cell phone` or `traffic light`. Then try lesson 3's app to see what the model finds, and how sure it is.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`object-detection`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/object-detection): an SSD MobileNet object detector.
- [`axevent`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axevent): sending events.

## Next

The model only knows COCO's 80 objects. In [lesson 5](../05-train/README.md) you train your own detector, for the things that matter to you, and run it on the camera.
