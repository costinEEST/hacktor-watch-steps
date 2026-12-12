# Hacktor Watch workshop, step by step

My work from the ROSEdu workshop "Hacktor Watch: Build Apps for an Open-Hardware Smartwatch
with Zephyr" (2026-12-12). Each `step-NN/` folder is the watch firmware as I left it after that
step, with the console, build and flash logs of that step in `step-NN/logs-shared/` (personal
details such as the watch id, Wi-Fi network and IP addresses replaced by placeholders).

Based on [hacktorwatch/hacktor-workshop](https://github.com/hacktorwatch/hacktor-workshop): each step started from the official
`step-NN` tag, with my changes on top. That code is licensed under the GNU GPL v3, and so is this
repository: see `LICENSE`. The changes from the official steps are mine.

## Two repositories

| Repository | What it holds |
|---|---|
| **hacktor-watch-steps** (this one) | The firmware I wrote: one folder per workshop step, each a complete Zephyr app, with its logs in `logs-shared/` and its screenshots in `screenshots/`. |
| **[smartwatch-with-zephyr](https://github.com/costinEEST/smartwatch-with-zephyr)** | Everything around it: the setup of the toolchain on an Intel Mac, a journal of the workshop day with every command, the code of each TODO explained and the output on the watch ([setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12)), an AI mentor skill, offline course pages, and the scripts that made this repo (`step.py`, `logrun.py`, `shell_send.py`). |

Each folder here was created with `step.py start N` from that repo: a copy of my previous step plus the official
changes of step N, so the folders also show how the firmware grew.

Build a step (Zephyr 4.4.0, board `esp32s3_devkitc/esp32s3/procpu`):

```bash
west build -b esp32s3_devkitc/esp32s3/procpu -d build-step-07 step-07
```
