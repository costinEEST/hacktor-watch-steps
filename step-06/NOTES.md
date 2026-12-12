# Step 6: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 6. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 6", points 1-6.

## Start

The first start with `step.py`'s "part yours, part theirs" warning, and it fired for `src/watchface.c`. Of my step 5
bonus, the 5 px minute hand survived and works (kept: an accessibility choice); two variables for the digital time
survived without the code that used them (removed: dead, and a compiler warning). After that `watchface.c` differs
from the official file in that one line, and the rest of `src/` matches the `step-06` tag.

New in this step: the MAX17048 fuel gauge on I2C and the charger's status pin (`app.overlay`), the fuel gauge
subsystem (`prj.conf`), `src/battery.c`, a battery icon and percentage on the watch face, and the battery in `app`.

## TODOs 6.1-6.2

- **6.1** (`battery_read_percent()` in `battery.c`): `fuel_gauge_get_prop()` with
  `FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE`, capped at 100. Errors come back as negative return values; the answer comes
  back through a pointer (`&val`).
- **6.2** (`update_battery()` in `watchface.c`): "96%" (`%%` is a literal percent sign), the bar
  `(percent * 12 + 50) / 100` px wide (multiply first), blue, or red at 20 % and below.

Screenshot: `screenshots/step06_battery.png`. `app` printed the same 96 %.

**The charging bolt**: at first, on USB, the charger pin said "not charging" because the charger had finished
(4.16 V). Unplugging and plugging back in started a new cycle: `app` said `battery: 95%, charging` at 4.200 V, and
`screenshots/step06_charging.png` shows the white bolt in the icon.

## Bonus

Both of the guide's ideas, plus a way to test the second:

- **Voltage in `app`:** `fuel_gauge_get_prop()` with `FUEL_GAUGE_VOLTAGE` (microvolts), printed as
  `voltage: 4.158 V` with integer division and remainder instead of `%f`.
- **`battery_test <0-100|off>`:** a shell command that makes the watch pretend a battery level; `app` marks it
  "(test value)". The value is an `atomic_t`: the shell thread writes it, the UI thread reads it.
- **Blink below 10 %:** a third LVGL timer fades the icon in and out every 500 ms. Opacity, not hiding, so the icon
  keeps its place and the number doesn't jump (`visibility: hidden` rather than `display: none`).

Screenshots: `screenshots/step06_low_on.png` and `step06_low_off.png`, the two halves of the blink at a pretend 7 %.

## Accessibility decisions

- Only the icon blinks; the number stays readable.
- One flash per second, far below WCAG's limit of three per second (2.3.1).
- Low battery is told three ways: the number, the red bar, the blink. It doesn't rest on telling red from blue.
- The organisers' blue `#008CFF` and red `#FF0000` are 6.2 : 1 and 5.3 : 1 on black, above WCAG's 3 : 1 for graphics.
- Left as it is: the organisers' 14 px battery percentage, small by the step 2 check.

## Things I learned

- **A warning that says "check this" is worth having**: the step 5 merge broke silently; the step 6 one was flagged
  and took two minutes to sort out.
- **Switch a test override off in the same breath.** I left `battery_test 7` on after the blink screenshots; it
  lives in RAM, unplugging doesn't restart the watch, so the face kept showing a pretend 7 % until the next console
  connection restarted it.
- **Screenshots block the UI thread.** Shots taken at the same spacing all landed on the same half of the blink;
  varying the `@sleep`s between them caught both halves.

## On the watch

No compiler warnings. Flash 463760 B after the TODOs, 463996 B with the bonus; RAM unchanged by the bonus.
