# Step 8: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 8. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 8", points 1-6.

## Start

`step.py` warned about `src/imu.c` (my step 7 fix survived, fine). It didn't warn about `src/imu.h`, and that was
the problem: the organisers added their new functions exactly where my step 7 bonus had put `STEP_LENGTH_CM` and
`imu_steps_to_m()`. Theirs won and nothing of mine was left, so the file looked "the same as theirs", but `main.c`
and `watchface.c` still call `imu_steps_to_m()`. I put the block back at the end of `imu.h`.

New in this step: the IMU's two interrupt lines as extra "buttons" (`app.overlay`), the IMU's wake-up interrupt
(`imu.c`), and `src/power.c`, which switches the display off after 30 s and back on for BOOT, a touch or a wrist
movement. Two threads meet at a semaphore: Zephyr's input thread reports, the main thread's power loop sleeps.

## TODOs 8.1-8.2

- **8.1** (`input_cb()`): a `switch` on `evt->code`: BOOT and touch set `wake_pending`, the IMU sets
  `imu_irq_pending` (the loop asks the chip over I2C before trusting it), then `k_sem_give()`. Quick on purpose, like
  a DOM event handler that only records what happened.
- **8.2** (`power_run()`): time up, `display_sleep()`; otherwise `k_sem_take()` with the time left, like
  `Promise.race([input, timeout])`, and a real input starts the 30 s again.

On the watch: on at 5 s, off at 45 s with the watch untouched, and BOOT, a touch and raising the wrist each brought
the display back.

## A misleading log line

The start-up line said `WHO_AM_I 0x00`. The identity check itself passes; the organisers' new code reads the
wake-up source register into the same `id` variable and then prints `id`. Fix: its own `wake_src` variable.

## Bonus

`wake_threshold [1-63]`, a shell command: without a number it shows the threshold (in steps and mg, 31.25 mg each)
and two counters, IMU interrupts ("movements") and those that woke the display; with a number it sets the threshold
until the next restart. `12x`, 0 and 64 are refused.

Tuning, the same brisk raises and shakes for about 20 s at each value: 3 → 8 movements, 6 → 14, 12 → 0, 20 → 0. The
organisers' default of 6 sits at the top of the useful range: kept.

## Two wrong fixes, undone

My first tuning run counted nothing, because I moved slowly: the detector reacts to change between samples 10 ms
apart, not to position. Before finding that out, I changed the chip twice on theories, latched interrupts and then
a high-pass filter, and each made it worse. One console session that switched the three settings from the shell
(`i2c write_byte`), under the same movement, settled it: high-pass 0 movements, latched 6, the organisers' original
16. Both changes are out; `imu.c` is the official file plus the bonus and two small fixes (step 7's start-up wait,
the `wake_src` variable).

Lesson: when a test disagrees with a theory, measure the alternatives side by side before changing code.

## Accessibility

Nothing visual changed in this step. One note for later: a display that turns off after 30 s can be too short for
someone who reads slowly; `DISPLAY_TIMEOUT_MS` at the top of `power.c` is the place to change it.

## On the watch

No compiler warnings. Flash 465076 B with the TODOs, 465312 B with the bonus. No screenshots: a dark display has
nothing to show, and taking one over the console restarts the watch.
