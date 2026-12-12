# Step 2: my notes

The official `README.md` in this folder describes the workshop firmware; this file describes what I changed in
step 2. Every command and its full output is in the journal:
[setup-log §24](https://github.com/costinEEST/smartwatch-with-zephyr/blob/main/.claude/skills/hacktor-watch-mentor/references/setup-log.md#24-workshop-day-step-by-step-2026-12-12),
"Step 2", points 1-11.

## TODOs 2.1-2.3

- **2.1** (`src/display.c`): backlight off, then the 3V3_2 rail on (GPIO 18), 250 ms to settle.
- **2.2** (`src/display.c`): backlight on once LVGL has drawn the first frame.
- **2.3** (`src/main.c`): a label "Hello, Costi!" in the middle of the screen.

Screenshot: `screenshots/step02_hello.png`.

## Bonus

All in `create_hello_screen()` in `src/main.c`; `prj.conf` already had the 24 and 32 px fonts.

| Change | Code | In CSS terms |
|---|---|---|
| Greeting colour | `lv_palette_main(LV_PALETTE_ORANGE)` (`#FF9800`) | `color: orange` |
| Greeting font | `&lv_font_montserrat_32` | `font: 32px Montserrat` |
| Greeting position | `lv_obj_align(label, LV_ALIGN_CENTER, 0, -20)` | centred, `translateY(-20px)` |
| Second label | "Zephyr + LVGL", `lv_color_hex(0x5AC8FA)`, 24 px, 26 px below the centre | a second `appendChild` |

Screenshot: `screenshots/step02_bonus.png`.

## Accessibility decisions

- **Contrast.** On the black background, WCAG 2 contrast ratios: orange 9.7 : 1, light blue 11.1 : 1. Both pass AAA
  (7 : 1). White would be 21 : 1; I kept the colours because both are well above the limit.
- **Colour blindness.** Orange and blue stay distinguishable with red-green colour blindness, and colour carries no
  meaning on this screen.
- **Size.** The second label started at 20 px (my first try). On a 1.28-inch 240×240 panel (assumed size) that is
  about 2.7 mm tall, with strokes about 2 px thick: hard to read at a glance with low vision. I moved it to 24 px
  (about 3.2 mm) and 2 px lower to keep the gap. The greeting at 32 px is about 4.3 mm.
- **Weight.** LVGL's built-in Montserrat has no bold, so a bigger size is the only way to thicker strokes without
  adding a font.
- **Fit on a round screen.** Both lines stay near the middle, where the circle is widest: 20 px above the centre it
  is still about 236 px wide; "Hello, Costi!" is about 190 px.

The numbers come from the colour values and the panel size, not from measuring the real screen; brightness and
sunlight change how it looks.

## Size

Flash: 431520 B after the TODOs, 499248 B with the 32 px font and the 20 px label, 506148 B with the 24 px label.
A font costs flash only once the code uses it; RAM didn't change (fonts stay in flash).
