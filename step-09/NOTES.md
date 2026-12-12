# Step 9: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 9. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 9", points 1-6.

## Start

The first start with `step.py`'s new NOTE ("nothing of yours is left"), for `src/power.c`: only my TODO 8.1 and 8.2
solutions, replaced by the organisers' equivalent code. Harmless. My bonuses of steps 5-8 came along.

New in this step: `src/haptic.c` for the DRV2605, the chip that drives the vibration motor and plays any of 123
effects from its ROM, but not in the build. Wiring it in is the step.

## TODOs 9.1-9.6

- **9.1** (`app.overlay`): `haptic: drv2605@5a` inside `&i2c1`, with the motor's settings from the guide; the
  property names come from the driver's binding, `zephyr/dts/bindings/haptics/ti,drv2605.yaml`.
- **9.2** (`prj.conf`): `CONFIG_HAPTICS=y`, `CONFIG_HAPTICS_DRV2605=y`.
- **9.3** (`CMakeLists.txt`): `src/haptic.c` in the sources. A build before any C passed: node, driver and file
  agree.
- **9.4** (`haptic_play_sequence()`): stop, load the list of effects, start; no start if loading failed.
- **9.5-9.6** (`main.c`): `haptic_init()` after `display_init()` (which powers the chip's rail), and a click once the
  watch has booted.

`device list` shows `drv2605@5a (READY)`; `buzz 1`, `buzz 14`, `buzz 47` and `buzz 52`, typed by hand in
`miniterm` with the watch in my hand, were all felt. In a scripted run I had missed the start-up click: a tap of a
few tens of milliseconds at an unknown moment.

## Bonus: a chime on every full hour

`src/chime.c` (new, in `CMakeLists.txt`) plays my own pattern, `HAPTIC_DOUBLE_CLICK`, `HAPTIC_PAUSE(300)`,
`HAPTIC_BUZZ`, at every full hour.

- It runs on a kernel timer (`k_work_delayable`), not an LVGL timer: the UI thread runs LVGL timers only while the
  display is on, so a chime from the watch face would be silent when it's dark.
- When it fires it checks the clock again (step 10 sets the clock from the network) and re-arms itself for the next
  full hour.
- Quiet hours 22:00-06:59.
- Shell: `chime` plays it now, `chime next` says when the next check is due.

On the watch: felt after `chime`, and then by itself at 17:00 with the console closed.

## Accessibility decisions

- The hourly chime makes the time something you can feel, not only see: for someone who can't see the display or
  isn't looking at it.
- The chime pattern is different from the start-up click, so the two can't be confused.
- Quiet hours, so a watch worn at night doesn't wake anyone.
- Not done: telling which hour by the number of pulses. A sequence holds 8 slots, effects and pauses together.

## On the watch

No compiler warnings. Flash 465744 B with the TODOs, 465916 B with the bonus.
