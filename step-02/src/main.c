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

static void create_hello_screen(void)
{
	lv_obj_t *screen = lv_screen_active();

	/* TODO 2.3 (done): a label with my name, a little above the middle of the screen. */
	lv_obj_t *label = lv_label_create(screen);

	lv_label_set_text_fmt(label, "Hello, %s!", CONFIG_HACKTOR_OWNER);
	/* Bonus: orange, in the 32 px font (CONFIG_LV_FONT_MONTSERRAT_32 in prj.conf). */
	lv_obj_set_style_text_color(label, lv_palette_main(LV_PALETTE_ORANGE), 0);
	lv_obj_set_style_text_font(label, &lv_font_montserrat_32, 0);
	/* Centred, then moved 20 px up to make room for the second label. */
	lv_obj_align(label, LV_ALIGN_CENTER, 0, -20);

	/* Bonus: a second label of my own, light blue, 24 px, 26 px below the middle. */
	lv_obj_t *subtitle = lv_label_create(screen);

	lv_label_set_text(subtitle, "Zephyr + LVGL");
	lv_obj_set_style_text_color(subtitle, lv_color_hex(0x5AC8FA), 0);
	lv_obj_set_style_text_font(subtitle, &lv_font_montserrat_24, 0);
	lv_obj_align(subtitle, LV_ALIGN_CENTER, 0, 26);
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
