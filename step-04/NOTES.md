# Step 4: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 4. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 4", points 1-5.

## Start

`step.py start 4` copied my step 3 (the first start that leaves out `NOTES.md` and `screenshots/`) and took the
organisers' `main.c`: the hello screen, the touch dot and my step 3 bonus are gone, and `main()` calls
`watchface_create()`. New: `src/watchface.c` with the dial.

## TODOs 4.1-4.2

- **4.1** (`place_polar()`): `dx = scaled(radius, lv_trigo_sin(angle))`, `dy = -scaled(radius, lv_trigo_cos(angle))`,
  then `lv_obj_align(obj, LV_ALIGN_CENTER, dx, dy)`. Like `r * Math.sin(a)` in JS, but in whole degrees and whole
  numbers: LVGL's sine is multiplied by 32768, and `scaled()` divides it back out and rounds. 0° is 12 o'clock,
  clockwise, so sine gives the horizontal part; the minus is there because screen y grows downwards. I negate the
  result, not the radius, so 12 and 6 o'clock round the same way.
- **4.2** (`create_dial()`): 60 marks, 6° apart, 115 px from the centre.

Screenshot: `screenshots/step04_dial.png` (12 at the top).

## Bonus

Three of the guide's four ideas:

- **Hour marks as lines, in their own colour:** each hour is a short orange (`#FF9800`) line pointing at the centre,
  105 to 118 px from it, 4 px wide with rounded ends, instead of a 9 px white dot.
- **My name under the 12:** light blue (`#5AC8FA`), 24 px.
- **Constants at the top of `watchface.c`**, next to the organisers' colours and sizes.

Screenshot: `screenshots/step04_bonus.png`.

**Why I skipped Roman numerals:** XII, III, VI and IX take longer to read than 12, 3, 6 and 9, especially at a glance,
with low vision or with dyslexia. They're also wider, and would crowd the edge of the small round screen.

## Accessibility decisions

The same choices as steps 2 and 3: both colours pass the strictest contrast level on black (WCAG AAA: 9.7 : 1 and
11.1 : 1) and are easy to tell apart with red-green colour blindness. Colour isn't the only cue either: hour marks
are lines, minute marks are dots.

## A C trap worth knowing

`lv_line_set_points()` keeps a pointer to the line's points instead of copying them. In JS an array lives as long as
something uses it. In C, an array declared inside a function disappears when the function returns, and the line
would then draw from whatever reuses that memory. So the points are `static`, meaning they live for the whole time the
firmware runs: 12 lines × 2 points × 8 bytes, the 192 bytes the RAM grew by.

## On the watch

The build had no warnings, and the flash wrote 462736 bytes and verified. That's the same size to the byte as without
the bonus, probably padding; the screenshot shows the new code is running.
