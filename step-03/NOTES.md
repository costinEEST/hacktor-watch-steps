# Step 3: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 3. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 3", points 1-6.

## Start

`step.py start 3` copied my step 2 and took the organisers' `main.c` and `display.c`. TODOs 2.1-2.2 are the same code
as mine; my step 2 bonus (orange 32 px greeting, second label) stays in `step-02/`. New in this step: the CST816 touch
controller on I2C1 (`app.overlay`), I2C and the input subsystem (`prj.conf`), and the touch driver started after the
power rail (`display.c`).

## TODOs 3.1-3.2

- **3.1** (`touch_cb()` in `src/main.c`): on `LV_EVENT_RELEASED` the dot is hidden; otherwise it moves under the
  finger (`lv_indev_get_point()`, minus half the dot size) and the console prints `touch x,y`.
- **3.2** (`create_hello_screen()`): `touch_cb` registered on the screen for `LV_EVENT_PRESSED`, `LV_EVENT_PRESSING`
  and `LV_EVENT_RELEASED`, the C version of three `addEventListener` calls.

Checked on the watch: edges at x 1 and 239, y 13 and 233; (0, 0) is top left even though the display is mounted
upside down. The screen is round, so the edges, not the corners, are where the values reach 0 and 239.

## Bonus

The guide offers two; I did both.

- **Tap counter:** each finger-down (`LV_EVENT_PRESSED`) adds one to a file-level `static` counter and updates a
  "Taps: N" label; the console prints `tap N`.
- **Two-colour dot:** orange (`#FF9800`) on the left half, light blue (`#5AC8FA`) on the right. The middle is
  measured (`lv_obj_get_width()`), not written as 120.

Screenshot: `screenshots/step03_bonus.png` ("Taps: 5"; no finger on the screen at that moment, so no dot).

## Accessibility decisions

The same as in step 2 (see `step-02/NOTES.md`):

- The counter is 24 px, white on black (contrast 21 : 1), 40 px above the bottom, where the round screen is still
  wide enough.
- The dot colours are step 2's pair: 9.7 : 1 and 11.1 : 1 on black (WCAG AAA), and distinguishable with red-green
  colour blindness.
- Colour isn't the only cue: the half of the screen is also shown by where the dot is.

## Things I learned

- **Opening the USB console restarts the watch** on the Mac, even with DTR and RTS held low. A restart sets the tap
  counter back to 0, so my first screenshots showed "Taps: 0" although the code worked (a console recording printed
  `tap 1` to `tap 19`). `tools/screenshot.py ... @sleep 50 @shot FILE` connects first, then waits, so taps made after
  the restart are in the picture.
- Flash: 455840 B after the TODOs, 484568 B with the bonus (the 24 px font). RAM grew by 8 bytes.
