# Hacktor Watch workshop firmware

Zephyr firmware for the [Hacktor Watch 2.0](https://github.com/hacktorwatch/Hacktor-Watch-2.0),
built step by step during the workshop: an analog watch face with date, battery level and step
count, wrist wake, vibration, notifications over Wi-Fi + MQTT, and a quiz you answer on your wrist.

It builds with stock Zephyr v4.4.0. Nothing in the Zephyr tree needs patching.

## Steps

The repository has one tag per workshop step, `step-01` to `step-11`, and `solution`. A tag
holds the firmware as you start that step: everything before it is done, and the work of the
step itself is marked with numbered `TODO` comments. The workshop guide (linked from the
repository description) explains each of them.

```sh
git switch -c mywatch step-01                    # start
git add -A && git commit -m "step 1 done"        # after each step: keep your work ...
git merge -X theirs step-02 -m "start step 2"    # ... and bring in the next step
git switch -C mywatch step-05                    # or: take the official step 5, drop your changes
```

## Before you start

You need the Zephyr workspace from
[lab 01](https://ocw.cs.pub.ro/courses/si/laboratoare/2026/01):

- Zephyr **v4.4.0** in `~/zephyrproject` (Windows: `C:\zephyrproject`), with its `.venv`
- Zephyr SDK **1.0.1** with the `xtensa-espressif_esp32s3_zephyr-elf` toolchain
- the Espressif radio blobs: `west blobs fetch hal_espressif`
- a USB-C cable that carries data, not only power

## Get the code

Clone this repository inside the workspace, next to the `zephyr` folder:

```sh
cd ~/zephyrproject
git clone <repository url> hacktor-workshop
```

## Personal settings

Your name, your watch id and the Wi-Fi password go into `local.conf`, which git ignores:

```sh
cd ~/zephyrproject/hacktor-workshop
cp local.conf.example local.conf      # then edit local.conf
```

Without a Wi-Fi name the watch works offline and keeps the radio off. The first build after
creating `local.conf` needs `-p` (see below), so that the build system notices the new file.

## Build, flash, talk to the watch

From the workspace root, with the virtual environment active:

```sh
cd ~/zephyrproject
source .venv/bin/activate              # Windows: .\.venv\Scripts\Activate.ps1

west build -b esp32s3_devkitc/esp32s3/procpu -d build-hacktor hacktor-workshop
west flash -d build-hacktor --esp-device PORT
python -m serial.tools.miniterm --dtr 0 --rts 0 PORT 115200
```

`PORT` is `/dev/cu.usbmodem...` on macOS, `/dev/ttyACM0` on Linux and `COM5` (or similar) on
Windows. Leave the serial terminal with `Ctrl+]` before flashing again. Add `-p` to `west build`
for a clean build.

On the watch console:

| Command | What it does |
|---|---|
| `hello` | says hello with your name |
| `app` | owner, clock, display, battery, steps, MQTT state |
| `buzz [1..123]` | plays a vibration effect |
| `notify <text>` | shows the notification popup, no network needed |
| `quiz [options] [seconds]` | shows a test question, no network needed |
| `kernel thread stacks` | stack use of every thread |
| `wifi scan`, `wifi status`, `net ping <ip>` | network diagnostics |

## Source layout

This is the finished firmware. Each step adds some of these files.

| File | Role |
|---|---|
| `app.overlay` | the watch hardware, described on top of the ESP32-S3 DevKitC board |
| `prj.conf` | which Zephyr features are built in |
| `Kconfig` | the workshop's own settings (`CONFIG_HACKTOR_...`) |
| `src/main.c` | boot sequence, MQTT handlers for time and notifications, shell commands |
| `src/display.c` | power rail, panel, LVGL, the UI thread, `ui_call()` |
| `src/clock.c` | wall time: build time at boot, network time once connected |
| `src/watchface.c` | dial, hands, date, battery, steps |
| `src/battery.c` | MAX17048 fuel gauge and charger status pin |
| `src/imu.c` | LSM6DSL step counter and wrist wake-up, by register access |
| `src/power.c` | display timeout and wake-up sources |
| `src/haptic.c` | DRV2605 vibration effects |
| `src/net.c` | Wi-Fi + MQTT on a background thread (provided ready-made) |
| `src/notify.c` | notification popup |
| `src/quiz.c` | quiz screen and answer logic |
| `src/screenshot.c` | optional `shot` command, see `tools/screenshot.py` |

LVGL is not thread-safe. Timers, event callbacks and MQTT handlers run on the UI thread and may
call LVGL directly. Any other thread wraps its LVGL calls in `lvgl_lock()` / `lvgl_unlock()`, or
hands them over with `ui_call()`.

## Laptop side

The tools in `tools/` need Python 3 and `pip install -r tools/requirements.txt`.

```sh
mosquitto -c tools/mosquitto.conf -v               # the broker
python3 tools/hub.py tools/questions.example.txt   # time, status board, notifications, quiz
python3 tools/fakewatch.py -n 25                   # optional: 25 simulated watches
python3 tools/notify.py "Pizza is here"            # one-off notification
python3 tools/screenshot.py PORT @shot face.png    # screenshot (CONFIG_HACKTOR_SCREENSHOT=y)
```

`hub.py` serves the projector page at <http://localhost:8000> and takes commands in its
terminal: `n <text>`, `n @<id> <text>`, `test`, `start`, Enter for the next step, `end`, `q`.

## MQTT topics

Payloads are plain ASCII, fields separated by spaces.

| Topic | Direction | Payload |
|---|---|---|
| `hacktor/time` | laptop to all | `<unix_epoch_s> <utc_offset_min>` |
| `hacktor/notify/all` | anyone to all | text, up to 64 characters |
| `hacktor/notify/<id>` | anyone to one watch | text, up to 64 characters |
| `hacktor/status/<id>` | watch to laptop | `<step> <battery_pct> <steps>`, retained; last will `offline` |
| `hacktor/quiz/question` | laptop to all | `<qid> <n_options> <time_limit_ms>` |
| `hacktor/quiz/answer/<id>` | watch to laptop | `<qid> <choice> <reaction_ms>`, QoS 1 |
| `hacktor/quiz/result/<id>` | laptop to one watch | `<qid> <correct 0/1> <points> <rank>` |
| `hacktor/quiz/end` | laptop to all | `<winner_id>` |

## Licence

GPL-3.0, see [LICENSE](LICENSE). Derived from
[Hacktor_Basic](https://github.com/dantudose/Hacktor_Basic) by Dan Tudose.
