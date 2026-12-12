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

#include "battery.h"
#include "clock.h"
#include "display.h"
#include "watchface.h"

int main(void)
{
	printk("\nHacktor Watch, step %d. Owner: %s\n", CONFIG_HACKTOR_STEP, CONFIG_HACKTOR_OWNER);

	/* The display comes first: it switches on the rail the other chips need. */
	if (display_init() < 0) {
		printk("No display. The shell still works: try 'device list'.\n");
		return 0;
	}

	/* The watch is usable without these, so a failure is only reported. */
	(void)battery_init();
	clock_init();

	/* Still single-threaded here: LVGL can be used without locking. */
	watchface_create();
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
	struct clock_time now;
	uint8_t percent = 0;
	const int battery_ret = battery_read_percent(&percent);

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "owner:   %s (step %d)", CONFIG_HACKTOR_OWNER, CONFIG_HACKTOR_STEP);
	clock_get(&now);
	shell_print(sh, "clock:   %04d-%02d-%02d %02d:%02d:%02d (%s)", now.year, now.month,
		    now.day, now.hour, now.minute, now.second,
		    clock_is_synced() ? "from the network" : "from the build time");
	shell_print(sh, "display: %s", display_is_on() ? "on" : "off");
	if (battery_ret == 0) {
		shell_print(sh, "battery: %u%%%s%s", percent,
			    battery_is_charging() ? ", charging" : "",
			    battery_is_test() ? " (test value)" : "");
	} else {
		shell_print(sh, "battery: not available (%d)", battery_ret);
	}

	/* Bonus: the voltage, from the same fuel gauge API. */
	int mv;

	if (battery_read_voltage_mv(&mv) == 0) {
		shell_print(sh, "voltage: %d.%03d V", mv / 1000, mv % 1000);
	}

	return 0;
}
SHELL_CMD_REGISTER(app, NULL, "Show the state of the watch", cmd_app);
