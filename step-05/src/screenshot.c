/*
 * Screenshot over the serial console, for documentation and for checking the
 * UI without looking at the watch. Built only with CONFIG_HACKTOR_SCREENSHOT=y.
 *
 * The "shot" shell command redraws the whole screen and prints every area
 * LVGL renders, as hex, between "@SHOT" and "@END". tools/screenshot.py turns
 * that into a PNG.
 */

#include <stdio.h>
#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/util.h>

#include "display.h"

/*
 * printk() goes through the logging subsystem, which queues messages and
 * drops them when a burst is too large. A screenshot is one big burst, so it
 * is written straight to the console UART instead.
 */
static const struct device *const console = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));

static bool capturing;
static bool hooked;

static void put(const char *text)
{
	while (*text != '\0') {
		uart_poll_out(console, *text++);
	}
}

/* LVGL calls this for every area, just before it goes to the panel. */
static void flush_start_cb(lv_event_t *event)
{
	static const char hex[] = "0123456789abcdef";
	static char line[SCREEN_SIZE * 4 + 2];
	const lv_area_t *area = lv_event_get_param(event);
	const lv_draw_buf_t *buf = lv_display_get_buf_active(lv_display_get_default());
	const int32_t width = lv_area_get_width(area);
	const int32_t height = lv_area_get_height(area);

	if (!capturing || buf == NULL || width > SCREEN_SIZE) {
		return;
	}

	snprintf(line, sizeof(line), "@A %d %d %d %d\n", (int)area->x1, (int)area->y1,
		 (int)area->x2, (int)area->y2);
	put(line);
	for (int32_t y = 0; y < height; y++) {
		/* RGB565, two bytes per pixel, low byte first. */
		const uint8_t *row = buf->data + (size_t)y * buf->header.stride;
		char *out = line;

		for (int32_t i = 0; i < width * 2; i++) {
			*out++ = hex[row[i] >> 4];
			*out++ = hex[row[i] & 0x0F];
		}
		*out = '\0';
		put("=");
		put(line);
		put("\n");
	}
}

/* Runs on the UI thread, which has the stack for rendering. */
static void take_shot(void *arg)
{
	ARG_UNUSED(arg);

	if (!hooked) {
		lv_display_add_event_cb(lv_display_get_default(), flush_start_cb,
					LV_EVENT_FLUSH_START, NULL);
		hooked = true;
	}

	put("\n@SHOT " STRINGIFY(SCREEN_SIZE) " " STRINGIFY(SCREEN_SIZE) "\n");
	capturing = true;
	lv_obj_invalidate(lv_screen_active());
	lv_refr_now(NULL);
	capturing = false;
	put("@END\n");
}

/* "bench 100 100": time ten redraws of a centred 100x100 area, panel transfer included. */
static struct {
	int32_t width;
	int32_t height;
} bench_request;

static void run_bench(void *arg)
{
	const lv_area_t area = {
		.x1 = SCREEN_CENTER - bench_request.width / 2,
		.y1 = SCREEN_CENTER - bench_request.height / 2,
		.x2 = SCREEN_CENTER - bench_request.width / 2 + bench_request.width - 1,
		.y2 = SCREEN_CENTER - bench_request.height / 2 + bench_request.height - 1,
	};
	char text[64];
	int64_t start;

	ARG_UNUSED(arg);

	lv_refr_now(NULL);
	start = k_uptime_get();
	for (int i = 0; i < 10; i++) {
		lv_obj_invalidate_area(lv_screen_active(), &area);
		lv_refr_now(NULL);
	}
	snprintf(text, sizeof(text), "@BENCH %dx%d: %d ms per redraw\n", (int)bench_request.width,
		 (int)bench_request.height, (int)((k_uptime_get() - start) / 10));
	put(text);
}

static int cmd_bench(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(sh);

	bench_request.width = CLAMP((argc > 1) ? atoi(argv[1]) : SCREEN_SIZE, 1, SCREEN_SIZE);
	bench_request.height = CLAMP((argc > 2) ? atoi(argv[2]) : SCREEN_SIZE, 1, SCREEN_SIZE);
	return ui_call(run_bench, NULL);
}
SHELL_CMD_ARG_REGISTER(bench, NULL, "Time screen redraws: bench [width] [height]", cmd_bench, 1, 2);

/* "fps": count the screen updates of the next three seconds. */
static uint32_t refresh_count;
static bool fps_hooked;

static void refr_ready_cb(lv_event_t *event)
{
	ARG_UNUSED(event);

	refresh_count++;
}

static void hook_fps(void *arg)
{
	ARG_UNUSED(arg);

	lv_display_add_event_cb(lv_display_get_default(), refr_ready_cb, LV_EVENT_REFR_READY, NULL);
}

static int cmd_fps(const struct shell *sh, size_t argc, char **argv)
{
	uint32_t before;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	if (!fps_hooked) {
		fps_hooked = true;
		(void)ui_call(hook_fps, NULL);
		k_msleep(100);
	}

	before = refresh_count;
	k_msleep(3000);
	shell_print(sh, "%u screen updates per second", (unsigned int)((refresh_count - before) / 3));
	return 0;
}
SHELL_CMD_REGISTER(fps, NULL, "Count screen updates per second", cmd_fps);

static int cmd_shot(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(sh);
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	return ui_call(take_shot, NULL);
}
SHELL_CMD_REGISTER(shot, NULL, "Dump the screen as hex (see tools/screenshot.py)", cmd_shot);
