/*
 * Hacktor Watch workshop firmware.
 *
 * main() brings the hardware up one module at a time and wires the modules
 * together.
 */

#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

#include "display.h"

#define DOT_SIZE 24

/* Bonus: the dot is orange on the left half, light blue on the right half. */
#define DOT_COLOR_LEFT  0xFF9800
#define DOT_COLOR_RIGHT 0x5AC8FA

static lv_obj_t *dot;
/* Bonus: how many times a finger came down on the screen, and where it is shown. */
static lv_obj_t *taps_label;
static unsigned int taps;

/* LVGL calls this while a finger is on the screen, and when it leaves. */
static void touch_cb(lv_event_t *event)
{
	lv_event_code_t code = lv_event_get_code(event);

	/* TODO 3.1 (done): the dot follows the finger and hides when it leaves. */
	if (code == LV_EVENT_RELEASED) {
		lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
		return;
	}

	/* Bonus: a new finger-down is a tap. */
	if (code == LV_EVENT_PRESSED) {
		taps++;
		lv_label_set_text_fmt(taps_label, "Taps: %u", taps);
		printk("tap %u\n", taps);
	}

	lv_point_t point;

	lv_indev_get_point(lv_indev_active(), &point);
	/* lv_obj_set_pos() places the top-left corner: shift by half the dot. */
	lv_obj_set_pos(dot, point.x - DOT_SIZE / 2, point.y - DOT_SIZE / 2);

	/* Bonus: the colour depends on the half of the screen the finger is in. */
	bool left = point.x < lv_obj_get_width(lv_screen_active()) / 2;

	lv_obj_set_style_bg_color(dot, lv_color_hex(left ? DOT_COLOR_LEFT : DOT_COLOR_RIGHT), 0);
	lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
	printk("touch %d,%d\n", (int)point.x, (int)point.y);
}

static void create_hello_screen(void)
{
	lv_obj_t *screen = lv_screen_active();
	lv_obj_t *label = lv_label_create(screen);

	lv_label_set_text_fmt(label, "Hello,\n%s!", CONFIG_HACKTOR_OWNER);
	lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(label, lv_color_white(), 0);
	lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_center(label);

	/* Bonus: the tap counter, 24 px (readable at a glance), near the bottom edge. */
	taps_label = lv_label_create(screen);
	lv_label_set_text(taps_label, "Taps: 0");
	lv_obj_set_style_text_font(taps_label, &lv_font_montserrat_24, 0);
	lv_obj_set_style_text_color(taps_label, lv_color_white(), 0);
	lv_obj_align(taps_label, LV_ALIGN_BOTTOM_MID, 0, -40);

	/* An orange dot, hidden until the screen is touched. */
	dot = lv_obj_create(screen);
	lv_obj_remove_style_all(dot);
	lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
	lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(dot, lv_palette_main(LV_PALETTE_ORANGE), 0);
	lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
	lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);

	/* TODO 3.2 (done): call touch_cb for finger down, moving and up. */
	lv_obj_add_event_cb(screen, touch_cb, LV_EVENT_PRESSED, NULL);
	lv_obj_add_event_cb(screen, touch_cb, LV_EVENT_PRESSING, NULL);
	lv_obj_add_event_cb(screen, touch_cb, LV_EVENT_RELEASED, NULL);
}

int main(void)
{
	printk("\nHacktor Watch, step %d. Owner: %s\n", CONFIG_HACKTOR_STEP, CONFIG_HACKTOR_OWNER);

	/* The display comes first: it switches on the rail the other chips need. */
	if (display_init() < 0) {
		printk("No display. The shell still works: try 'device list'.\n");
		return 0;
	}

	/* Still single-threaded here: LVGL can be used without locking. */
	create_hello_screen();
	display_start();

	/* Show the first frame. main() ends here; the UI thread keeps running. */
	(void)display_wake();

	return 0;
}

/* ---------------------------------------------------------------- shell */

static int cmd_hello(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "Hello from %s's watch!", CONFIG_HACKTOR_OWNER);
	return 0;
}
SHELL_CMD_REGISTER(hello, NULL, "Say hello", cmd_hello);

static int cmd_app(const struct shell *sh, size_t argc, char **argv)
{

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "owner:   %s (step %d)", CONFIG_HACKTOR_OWNER, CONFIG_HACKTOR_STEP);
	shell_print(sh, "display: %s", display_is_on() ? "on" : "off");

	return 0;
}
SHELL_CMD_REGISTER(app, NULL, "Show the state of the watch", cmd_app);
