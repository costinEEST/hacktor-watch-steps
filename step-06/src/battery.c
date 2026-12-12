#include "battery.h"

#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/fuel_gauge.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

static const struct device *const gauge = DEVICE_DT_GET(DT_NODELABEL(fuel_gauge));
static const struct gpio_dt_spec charger_status =
	GPIO_DT_SPEC_GET(DT_NODELABEL(charger_status), gpios);

static bool gauge_ready;
static bool charger_ready;
/*
 * Bonus: a level set by hand from the shell, to see the low-battery look
 * without draining the battery; -1 = off. atomic: the shell thread writes it,
 * the UI thread reads it.
 */
static atomic_t test_percent = ATOMIC_INIT(-1);

int battery_init(void)
{
	int ret;

	if (gpio_is_ready_dt(&charger_status) &&
	    gpio_pin_configure_dt(&charger_status, GPIO_INPUT) == 0) {
		charger_ready = true;
	} else {
		printk("battery: charger status pin is not available\n");
	}

	/* Deferred-init device, like the display: start its driver now. */
	ret = device_init(gauge);
	if (ret < 0 && ret != -EALREADY) {
		printk("battery: fuel gauge init failed: %d\n", ret);
		return ret;
	}
	if (!device_is_ready(gauge)) {
		printk("battery: fuel gauge is not ready\n");
		return -ENODEV;
	}

	gauge_ready = true;
	return 0;
}

int battery_read_percent(uint8_t *percent)
{
	union fuel_gauge_prop_val val;
	int ret;

	if (atomic_get(&test_percent) >= 0) {
		*percent = (uint8_t)atomic_get(&test_percent);
		return 0;
	}
	if (!gauge_ready) {
		return -ENODEV;
	}

	/* TODO 6.1 (done): one call to Zephyr's fuel gauge API, the same for every chip. */
	ret = fuel_gauge_get_prop(gauge, FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE, &val);
	if (ret < 0) {
		return ret;
	}
	/* The estimate can overshoot a little on a full battery. */
	*percent = MIN(val.relative_state_of_charge, 100);
	return 0;
}

bool battery_is_charging(void)
{
	/* The pin is declared active-low in the overlay, so 1 means "charging". */
	return charger_ready && gpio_pin_get_dt(&charger_status) > 0;
}

/* Bonus: the same API, another property. The driver answers in microvolts. */
int battery_read_voltage_mv(int *mv)
{
	union fuel_gauge_prop_val val;
	int ret;

	if (!gauge_ready) {
		return -ENODEV;
	}
	ret = fuel_gauge_get_prop(gauge, FUEL_GAUGE_VOLTAGE, &val);
	if (ret < 0) {
		return ret;
	}
	*mv = val.voltage / 1000;
	return 0;
}

bool battery_is_test(void)
{
	return atomic_get(&test_percent) >= 0;
}

/* Bonus: "battery_test 7" pretends the battery is at 7 %; "battery_test off" stops. */
static int cmd_battery_test(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	if (strcmp(argv[1], "off") == 0) {
		atomic_set(&test_percent, -1);
		shell_print(sh, "battery: the fuel gauge again");
		return 0;
	}

	int percent = atoi(argv[1]);

	if (percent < 0 || percent > 100) {
		shell_error(sh, "usage: battery_test <0-100|off>");
		return -EINVAL;
	}
	atomic_set(&test_percent, percent);
	shell_print(sh, "battery: pretending %d%% (the watch face follows within 10 s)", percent);
	return 0;
}
SHELL_CMD_ARG_REGISTER(battery_test, NULL, "Pretend a battery level: <0-100|off>", cmd_battery_test,
		       2, 0);
