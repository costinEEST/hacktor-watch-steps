#include "display.h"

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define POWER_SETTLE_MS      250
#define UI_THREAD_STACK_SIZE 8192
#define UI_THREAD_PRIORITY   5
#define UI_SLEEP_MIN_MS      5
#define UI_SLEEP_MAX_MS      20
#define UI_SLEEP_OFF_MS      200
#define UI_JOB_QUEUE_LEN     16

/* The devices and pins come from app.overlay, by node label or "chosen" name. */
static const struct device *const lcd = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
static const struct device *const touch = DEVICE_DT_GET(DT_CHOSEN(zephyr_touch));
static const struct gpio_dt_spec backlight =
	GPIO_DT_SPEC_GET(DT_NODELABEL(lcd_backlight), gpios);
static const struct gpio_dt_spec periph_power =
	GPIO_DT_SPEC_GET(DT_NODELABEL(periph_power), gpios);

struct ui_job {
	ui_fn_t fn;
	void *arg;
};

K_MSGQ_DEFINE(ui_jobs, sizeof(struct ui_job), UI_JOB_QUEUE_LEN, 4);
K_THREAD_STACK_DEFINE(ui_stack, UI_THREAD_STACK_SIZE);
static struct k_thread ui_thread;
static atomic_t panel_on;

int display_init(void)
{
	int ret;

	if (!gpio_is_ready_dt(&backlight) || !gpio_is_ready_dt(&periph_power)) {
		printk("display: GPIO controller is not ready\n");
		return -ENODEV;
	}

	/* Backlight off until there is a frame to show, then power the rail. */
	ret = gpio_pin_configure_dt(&backlight, GPIO_OUTPUT_INACTIVE);
	if (ret < 0) {
		return ret;
	}
	ret = gpio_pin_configure_dt(&periph_power, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return ret;
	}
	k_msleep(POWER_SETTLE_MS);

	/*
	 * The panel node has zephyr,deferred-init: Zephyr skipped its driver at
	 * boot, because the panel had no power then. Start it now.
	 */
	ret = device_init(lcd);
	if (ret < 0 && ret != -EALREADY) {
		printk("display: panel init failed: %d\n", ret);
		return ret;
	}
	if (!device_is_ready(lcd)) {
		printk("display: panel is not ready\n");
		return -ENODEV;
	}

	/* Creates the LVGL display and the pointer device for the touch panel. */
	ret = lvgl_init();
	if (ret < 0) {
		printk("display: LVGL init failed: %d\n", ret);
		return ret;
	}

	/* The touch controller sits on the same rail, so it also starts late. */
	ret = device_init(touch);
	if ((ret < 0 && ret != -EALREADY) || !device_is_ready(touch)) {
		printk("display: touch init failed (%d), continuing without touch\n", ret);
	}

	lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), 0);
	lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, 0);

	return 0;
}

static void ui_thread_fn(void *arg1, void *arg2, void *arg3)
{
	struct ui_job job;

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	while (1) {
		uint32_t sleep_ms = UI_SLEEP_OFF_MS;

		if (display_is_on()) {
			/* Runs LVGL timers, input, animations and redraws. */
			lvgl_lock();
			sleep_ms = lv_timer_handler();
			lvgl_unlock();
			sleep_ms = CLAMP(sleep_ms, UI_SLEEP_MIN_MS, UI_SLEEP_MAX_MS);
		}

		/* Sleep until LVGL needs us again, or until another thread posts a job. */
		while (k_msgq_get(&ui_jobs, &job, K_MSEC(sleep_ms)) == 0) {
			lvgl_lock();
			job.fn(job.arg);
			lvgl_unlock();
			sleep_ms = 0;
		}
	}
}

void display_start(void)
{
	k_thread_create(&ui_thread, ui_stack, K_THREAD_STACK_SIZEOF(ui_stack),
			ui_thread_fn, NULL, NULL, NULL, UI_THREAD_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&ui_thread, "ui");
}

int ui_call(ui_fn_t fn, void *arg)
{
	const struct ui_job job = {.fn = fn, .arg = arg};

	return k_msgq_put(&ui_jobs, &job, K_NO_WAIT);
}

int display_wake(void)
{
	int ret;

	ret = display_blanking_off(lcd);
	if (ret < 0 && ret != -ENOSYS) {
		printk("display: blanking off failed: %d\n", ret);
		return ret;
	}

	/* Draw a fresh frame before the backlight makes it visible. */
	lvgl_lock();
	lv_obj_invalidate(lv_screen_active());
	lv_refr_now(NULL);
	lvgl_unlock();

	ret = gpio_pin_set_dt(&backlight, 1);
	if (ret < 0) {
		return ret;
	}

	atomic_set(&panel_on, 1);
	return 0;
}

void display_sleep(void)
{
	atomic_set(&panel_on, 0);
	(void)gpio_pin_set_dt(&backlight, 0);
	(void)display_blanking_on(lcd);

	/*
	 * The 3V3_2 rail stays up. It also feeds the touch panel and the haptic
	 * driver, and switching it off while they sit on the shared I2C bus
	 * blocks the bus for everyone else. It also lets a touch wake the watch.
	 */
}

bool display_is_on(void)
{
	return atomic_get(&panel_on) != 0;
}
