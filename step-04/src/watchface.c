#include "watchface.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include "display.h"

/* Colours are 0xRRGGBB. */
#define COLOR_FG     lv_color_white()
/* Bonus: the colours of step 2, both WCAG AAA on black (9.7:1 and 11.1:1). */
#define COLOR_HOUR   lv_color_hex(0xFF9800)
#define COLOR_NAME   lv_color_hex(0x5AC8FA)

/* The dial: distances from the screen centre and sizes, in pixels. */
#define TICK_RADIUS    115
#define TICK_MINOR     3 /* diameter of a minute dot */
#define TICK_MAJOR     9 /* diameter of an hour dot (unused: the bonus draws lines) */
#define NUMERAL_RADIUS 92

/* Bonus: the hour marks are short radial lines instead of big dots. */
#define HOUR_LINE_INNER 105 /* from this distance from the centre ... */
#define HOUR_LINE_OUTER 118 /* ... to this one */
#define HOUR_LINE_WIDTH 4
/* Bonus: my name under the 12, this many pixels above the centre. */
#define NAME_OFFSET_Y   (-52)

/*
 * length * sin(angle), or length * cos(angle), rounded to whole pixels.
 * LVGL's integer trigonometry returns its results multiplied by 32768, so the
 * product is shifted back down by 15 bits. Adding half first makes it round.
 */
static int32_t scaled(int32_t length, int32_t trig)
{
	return (length * trig + LV_TRIGO_SIN_MAX / 2) >> LV_TRIGO_SHIFT;
}

/*
 * Put the centre of obj at `radius` pixels from the screen centre.
 * `angle` is in degrees, clockwise, 0 = 12 o'clock.
 */
static void place_polar(lv_obj_t *obj, int32_t radius, int32_t angle)
{
	/*
	 * TODO 4.1 (done): from polar to screen coordinates. sin gives the part to
	 * the right, cos the part up; screen y grows downwards, hence the minus.
	 */
	int32_t dx = scaled(radius, lv_trigo_sin(angle));
	int32_t dy = -scaled(radius, lv_trigo_cos(angle));

	lv_obj_align(obj, LV_ALIGN_CENTER, dx, dy);
}

static lv_obj_t *create_dot(lv_obj_t *parent, int32_t diameter, lv_color_t color)
{
	lv_obj_t *dot = lv_obj_create(parent);

	/* A plain object without the default theme, shaped into a filled circle. */
	lv_obj_remove_style_all(dot);
	lv_obj_set_size(dot, diameter, diameter);
	lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(dot, color, 0);
	lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

	return dot;
}

static lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color,
			      const char *text)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_style_text_font(label, font, 0);
	lv_obj_set_style_text_color(label, color, 0);
	lv_label_set_text(label, text);

	return label;
}

/*
 * Bonus: a line from `inner` to `outer` pixels from the centre, at `angle`.
 * LVGL keeps a pointer to the points instead of copying them, so they must
 * outlive the line: the caller passes storage that is never freed.
 */
static void create_radial_line(lv_obj_t *parent, lv_point_precise_t points[2], int32_t inner,
			       int32_t outer, int32_t angle)
{
	int32_t centre = lv_display_get_horizontal_resolution(NULL) / 2;
	int32_t sin_a = lv_trigo_sin(angle);
	int32_t cos_a = lv_trigo_cos(angle);
	lv_obj_t *line = lv_line_create(parent);

	/* Screen coordinates; the line object sits at (0, 0), so they need no shifting. */
	points[0].x = centre + scaled(inner, sin_a);
	points[0].y = centre - scaled(inner, cos_a);
	points[1].x = centre + scaled(outer, sin_a);
	points[1].y = centre - scaled(outer, cos_a);
	lv_line_set_points(line, points, 2);

	lv_obj_set_style_line_width(line, HOUR_LINE_WIDTH, 0);
	lv_obj_set_style_line_color(line, COLOR_HOUR, 0);
	lv_obj_set_style_line_rounded(line, true, 0);
	lv_obj_set_pos(line, 0, 0);
}

static void create_dial(lv_obj_t *screen)
{
	static const char *const numerals[4] = {"12", "3", "6", "9"};
	/* static: the points must live as long as the lines (see create_radial_line). */
	static lv_point_precise_t hour_lines[12][2];

	/* TODO 4.2 (done): 60 minute marks, 6 degrees apart; every fifth is an hour. */
	for (int minute = 0; minute < 60; minute++) {
		if (minute % 5 == 0) {
			/* Bonus: an orange line instead of a big white dot. */
			create_radial_line(screen, hour_lines[minute / 5], HOUR_LINE_INNER,
					   HOUR_LINE_OUTER, minute * 6);
			continue;
		}
		place_polar(create_dot(screen, TICK_MINOR, COLOR_FG), TICK_RADIUS, minute * 6);
	}

	/* 12, 3, 6 and 9, a quarter turn apart. */
	for (int i = 0; i < 4; i++) {
		place_polar(create_label(screen, &lv_font_montserrat_24, COLOR_FG, numerals[i]),
			    NUMERAL_RADIUS, i * 90);
	}

	/* Bonus: my name under the 12. */
	lv_obj_align(create_label(screen, &lv_font_montserrat_24, COLOR_NAME, CONFIG_HACKTOR_OWNER),
		     LV_ALIGN_CENTER, 0, NAME_OFFSET_Y);
}

void watchface_update(void)
{
}

void watchface_create(void)
{
	lv_obj_t *screen = lv_screen_active();

	lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

	create_dial(screen);
	watchface_update();
}
