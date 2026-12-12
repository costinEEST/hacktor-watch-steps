# Step 5: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 5. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 5", points 1-7.

## Start: a broken merge, repaired

`step.py start 5` reported that the organisers' `watchface.c` won where we both changed lines. But my step 4 bonus
had also added code nobody else touched (the radial-line helper and the label with my name), and that stayed, while
the constants it uses were in a hunk where theirs won. The file wouldn't have compiled, and even fixed it wouldn't
fit step 5: the hour markers need the big hour dots back, and my name would overlap the new date label.

So `src/watchface.c` started as the organisers' version from the `step-05` tag, and all of `src/` matched the tag
before I began. My step 4 bonus stays in `step-04/`. Lesson: after a start, check files where a bonus added code.

New in this step: `src/clock.c` (the time as the build time plus `k_uptime_get()`), the three hands as rotated
pictures, red markers on the dial, and the date label.

## TODOs 5.1-5.3

- **5.1** (`update_hands()`): three angles in tenths of a degree from milliseconds since midnight:
  `(ms % 60000) * 3 / 50`, `(ms % 3600000) / 1000`, `(ms % 43200000) / 12000`.
- **5.2** (`watchface_create()`): two `lv_timer_create()` calls, the C version of `setInterval`: hands every 33 ms,
  date every second.
- **5.3** (`update_date()`): "Sat 12 Dec" with `lv_label_set_text_fmt()`; `month_names[now.month - 1]`.

Screenshots: `screenshots/step05_hands.png` and `step05_hands_5s.png`, 5 s apart: the second hand moved, the date is
right, and the time is the build time.

## Bonus

All three of the guide's ideas:

- **A ticking second hand:** `(ms % 60000) / 1000 * 60`, whole seconds only. A `SECOND_TICKS` switch at the top
  brings the sweep back. The hand now costs one redraw per second instead of thirty.
- **The time as digits:** "14:05", 24 px, 46 px below the centre (the date's mirror image), rewritten only when the
  minute changes. Created before the hands, so they pass over it.
- **A wider minute hand:** `MINUTE_HAND_WIDTH` 3 → 5.

Screenshots: `screenshots/step05_bonus.png` and `step05_bonus_2s.png`.

## Accessibility decisions

- Digits are quicker to read than hands for many people, and exact.
- A 5 px minute hand stands out from the 2 px second hand and is easier to see at a glance.
- The digits are 24 px, the size the step 2 check settled on, in the organisers' grey `#C0C0C0`: 11.5 : 1 on black
  (WCAG AAA).
- Left as it is: the organisers' date at 14 px, small by the step 2 check.

## C lessons from this step

- **Integers overflow silently.** In JS a number is exact up to 2^53; a C `uint32_t` stops at 4294967295 and wraps
  around with no error. `ms * 3600` would reach 3.1 × 10^11, so: reduce first (`ms % 60000`), and simplify the
  fraction (× 3 / 50 instead of × 3600 / 60000).
- **Arrays aren't checked.** `month_names[now.month]` for December would read past the end of the array: garbage or
  a crash, where JS gives `undefined`.
- **Integer division floors.** `/ 1000 * 60` makes the ticking hand; `* 60 / 1000` would sweep.

## On the watch

No compiler warnings. Flash 463008 B after the TODOs, 463024 B with the bonus. RAM grew by 9 KB for the hand
pictures, and by 824 B more for the wider minute hand. The watch runs a couple of minutes late: the clock starts at
the build time, and every console connection restarts the watch and the clock with it. Step 10 gets the real time
from the network.
