# Step 7: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 7. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 7", points 1-8.

## Start

`step.py` warned that `src/battery.c` and `src/watchface.c` are part mine, part theirs.

- `battery.c`, `battery.h`, `main.c`: my step 6 bonus survived whole (voltage, `battery_test`, "(test value)").
- `watchface.c`: the call that starts the blink timer survived, but `blink_timer_cb()` itself didn't: the build
  would have failed. Step 7 doesn't touch the battery, so I copied the function back from step 6.

New in this step: the LSM6DSL accelerometer and gyroscope at I2C address 0x6A (`app.overlay`), with no Zephyr
driver: `src/imu.c` talks to its registers directly, from the datasheet. And a shoe with the step count on the face.

## TODOs 7.1-7.3

Before any code, the shell: `i2c scan` found 0x36 (fuel gauge), 0x58, 0x5a, 0x6a (IMU) and 0x75, and register 0x0F
of 0x6a read 0x6a.

- **7.1** (`imu_init()`): read `WHO_AM_I`, two errors: no answer at all, or an answer that isn't 0x6A.
- **7.2** (the `setup[]` table): the accelerometer on (`CTRL1_XL`, 104 Hz, ±2 g), then the pedometer that uses it
  (`CTRL10_C`, `FUNC_EN | PEDO_EN`).
- **7.3** (`imu_read_steps()`): both count registers in one I2C transaction, joined low byte first with
  `sys_get_le16()`, like `DataView.getUint16(0, true)`.

The count went up to 8 while I walked. `screenshots/step07_steps.png` shows 0: the chip adds the first steps all at
once, after a run with a walking rhythm, and the screenshot came just before.

## Bonus

- **Distance:** `STEP_LENGTH_CM 70` and `imu_steps_to_m()` in `imu.h` (32-bit, since 65535 × 70 overflows 16 bits).
  On the face, a line under the steps: "54 m", or "1.3 km" from a kilometre. In `app`:
  `steps:   78 (about 0.054 km)`. Calories skipped: they need weight and pace.
- **`steps_reset`:** a shell command that calls the organisers' `imu_reset_steps()`.

`screenshots/step07_bonus.png` shows the distance line ("0 m", taken before the fix below).

## A fix in the organisers' code

At start-up the count sometimes stayed at 0 however long I walked: two minutes of `steps: 0`, then `steps_reset`
and 11 steps 10 s later. The registers read what the code writes and the accelerometer works, so the chip counts,
but only after a reset made once it's running. `imu_init()` reset it a fraction of a millisecond after switching
the accelerometer on, and that reset sometimes doesn't take. The fix is `k_msleep(100)` before that reset, with a
comment. After it: 11, 22, 32 … 78 steps from start-up, and `steps_reset` back to 0. One good run after a fix for a
race isn't proof, but it fits what the logs show. Worth telling the organisers.

## Accessibility decisions

- The distance has its own line and always its unit, so it can't be read as part of the count.
- Same grey `#C0C0C0` (11.5 : 1 on black) and 14 px as the organisers' other readouts. 14 px is small by the step 2
  check; left as it is for consistency, as in step 6.

## On the watch

No compiler warnings. Flash 464892 B with the TODOs, 465032 B with the bonus.
