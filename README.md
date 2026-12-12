# Hacktor Watch workshop, step by step

My work from the ROSEdu workshop "Hacktor Watch: Build Apps for an Open-Hardware Smartwatch
with Zephyr" (2026-12-12). Each `step-NN/` folder is the watch firmware as I left it after that
step, with the console, build and flash logs of that step in `step-NN/logs-shared/` (personal
details such as the watch id, Wi-Fi network and IP addresses replaced by placeholders).

Based on [hacktorwatch/hacktor-workshop](https://github.com/hacktorwatch/hacktor-workshop): each step started from the official
`step-NN` tag, with my changes on top. That code is licensed under the GNU GPL v3, and so is this
repository: see `LICENSE`. The changes from the official steps are mine.

Build a step (Zephyr 4.4.0, board `esp32s3_devkitc/esp32s3/procpu`):

```bash
west build -b esp32s3_devkitc/esp32s3/procpu -d build-step-07 step-07
```
