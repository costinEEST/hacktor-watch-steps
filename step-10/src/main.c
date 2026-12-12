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
#include "chime.h"
#include "clock.h"
#include "display.h"
#include "haptic.h"
#include "imu.h"
#include "net.h"
#include "notify.h"
#include "power.h"
#include "watchface.h"

#define STATUS_PERIOD_S 10

static char status_topic[NET_TOPIC_MAX];
static char notify_topic[NET_TOPIC_MAX];
static char reply_topic[NET_TOPIC_MAX]; /* bonus: hacktor/reply/<id> */

/* hacktor/time: "<unix_epoch_s> <utc_offset_min>", sent by the laptop every few seconds. */
static void on_time(const char *topic, const char *payload)
{
	ARG_UNUSED(topic);

	/*
	 * TODO 10.2 (done): "1796817550 120". strtoll() stops at the space and
	 * says where (`end`); strtol() goes on from there. A payload that isn't
	 * two numbers leaves the clock alone instead of setting it to 1970.
	 */
	char *end;
	const long long unix_s = strtoll(payload, &end, 10);

	if (end == payload) {
		return;
	}

	const char *rest = end;
	const long offset_min = strtol(rest, &end, 10);

	if (end == rest) {
		return;
	}
	clock_set(unix_s, (int)offset_min);
}

/* hacktor/notify/all and hacktor/notify/<id>: a line of text. */
static void on_notify(const char *topic, const char *payload)
{
	ARG_UNUSED(topic);

	/*
	 * TODO 10.3 (done): the popup, a vibration, and the display kept on while
	 * the popup is up (the watch may have been dark). The long alert, so a
	 * message can't be mistaken for the boot click or the hourly chime.
	 */
	notify_show(payload);
	(void)haptic_play(HAPTIC_ALERT_750MS);
	power_stay_awake(NOTIFY_SHOW_MS + 1000);
}

/*
 * Bonus: a tap on the popup answers on hacktor/reply/<id> with "seen: <text>",
 * so whoever sent it knows it was read. Like a read receipt. QoS 1: the broker
 * confirms it got the message (net.c sends it once, though, without resending).
 */
static void on_popup_tap(const char *text)
{
	char payload[NET_PAYLOAD_MAX];

	snprintk(payload, sizeof(payload), "seen: %s", text);
	(void)net_publish(reply_topic, payload, NET_QOS_1);
}

/* hacktor/status/<id>: "<step> <battery_pct> <steps>", so the laptop sees who is alive. */
static void status_work_fn(struct k_work *work)
{
	struct k_work_delayable *dwork = k_work_delayable_from_work(work);
	char payload[32];
	uint8_t percent = 0;
	uint16_t steps = 0;

	if (net_is_connected()) {
		(void)battery_read_percent(&percent);
		(void)imu_read_steps(&steps);
		snprintk(payload, sizeof(payload), "%d %u %u", CONFIG_HACKTOR_STEP, percent, steps);
		(void)net_publish_retained(status_topic, payload);
	}

	(void)k_work_reschedule(dwork, K_SECONDS(STATUS_PERIOD_S));
}
static K_WORK_DELAYABLE_DEFINE(status_work, status_work_fn);

static void network_setup(void)
{
	snprintk(status_topic, sizeof(status_topic), "hacktor/status/%s", net_watch_id());
	snprintk(notify_topic, sizeof(notify_topic), "hacktor/notify/%s", net_watch_id());
	snprintk(reply_topic, sizeof(reply_topic), "hacktor/reply/%s", net_watch_id());

	/* TODO 10.4 (done): the time, messages for everyone, messages for this watch. */
	(void)net_subscribe("hacktor/time", on_time);
	(void)net_subscribe("hacktor/notify/all", on_notify);
	(void)net_subscribe(notify_topic, on_notify);

	/* If the watch drops off the network, the broker publishes this for us. */
	(void)net_set_last_will(status_topic, "offline");

	if (net_start() == 0) {
		(void)k_work_schedule(&status_work, K_SECONDS(STATUS_PERIOD_S));
	}
}

int main(void)
{
	printk("\nHacktor Watch, step %d. Owner: %s, id: %s\n", CONFIG_HACKTOR_STEP,
	       CONFIG_HACKTOR_OWNER, net_watch_id());

	/* The display comes first: it switches on the rail the other chips need. */
	if (display_init() < 0) {
		printk("No display. The shell still works: try 'device list'.\n");
		return 0;
	}

	/* The watch is usable without these, so a failure is only reported. */
	(void)battery_init();
	(void)imu_init();
	(void)haptic_init();
	clock_init();

	/* Still single-threaded here: LVGL can be used without locking. */
	watchface_create();
	notify_init();
	display_start();

	network_setup(); /* TODO 10.5 (done): Wi-Fi and MQTT start on their own thread */
	notify_set_tap_handler(on_popup_tap); /* bonus: a read receipt */

	/* A short click says "I have booted". */
	(void)haptic_play(HAPTIC_CLICK);
	chime_init(); /* bonus (step 9): a vibration on every full hour */

	/* The main thread becomes the power manager. This call never returns. */
	power_run();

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
	uint16_t steps = 0;
	const int steps_ret = imu_read_steps(&steps);

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "owner:   %s (id %s, step %d)", CONFIG_HACKTOR_OWNER, net_watch_id(),
		    CONFIG_HACKTOR_STEP);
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
	if (steps_ret == 0) {
		const uint32_t m = imu_steps_to_m(steps);

		/* Bonus: the distance, from the guide's 0.7 m a step. */
		shell_print(sh, "steps:   %u (about %u.%03u km)", steps, (unsigned int)(m / 1000),
			    (unsigned int)(m % 1000));
	} else {
		shell_print(sh, "steps:   not available (%d)", steps_ret);
	}
	shell_print(sh, "mqtt:    %s", net_is_connected() ? "connected" : "not connected");

	/* Bonus: the voltage, from the same fuel gauge API. */
	int mv;

	if (battery_read_voltage_mv(&mv) == 0) {
		shell_print(sh, "voltage: %d.%03d V", mv / 1000, mv % 1000);
	}

	return 0;
}
SHELL_CMD_REGISTER(app, NULL, "Show the state of the watch", cmd_app);

/* Bonus: "steps_reset" starts the count again from 0; the face follows within a second. */
static int cmd_steps_reset(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	const int ret = imu_reset_steps();

	if (ret < 0) {
		shell_error(sh, "steps: reset failed (%d)", ret);
		return ret;
	}
	shell_print(sh, "steps: reset to 0");
	return 0;
}
SHELL_CMD_REGISTER(steps_reset, NULL, "Start the step count again from 0", cmd_steps_reset);

/*
 * Bonus (step 8): "wake_threshold" shows how hard the wrist has to move to wake
 * the display, and how often it did; "wake_threshold 12" changes it until the
 * next restart. One step is 31.25 mg (1/64 of the +-2 g range).
 */
static int cmd_wake_threshold(const struct shell *sh, size_t argc, char **argv)
{
	uint8_t threshold;
	uint32_t movements;
	uint32_t wakes;
	int ret;

	if (argc == 2) {
		char *end;
		const long value = strtol(argv[1], &end, 10);

		if (*end != '\0' || value < 1 || value > 63) {
			shell_error(sh, "usage: wake_threshold [1-63]");
			return -EINVAL;
		}
		ret = imu_set_wake_threshold((uint8_t)value);
		if (ret < 0) {
			shell_error(sh, "wake threshold: write failed (%d)", ret);
			return ret;
		}
	}

	ret = imu_get_wake_threshold(&threshold);
	if (ret < 0) {
		shell_error(sh, "wake threshold: read failed (%d)", ret);
		return ret;
	}
	imu_wake_stats(&movements, &wakes);
	shell_print(sh, "wake threshold: %u (%u mg)", threshold, threshold * 125U / 4U);
	shell_print(sh, "since start-up: %u movements, %u wakes", movements, wakes);
	return 0;
}
SHELL_CMD_ARG_REGISTER(wake_threshold, NULL, "Wrist wake threshold: [1-63]", cmd_wake_threshold, 1,
		       1);

/* "notify Hello there" shows the popup without needing a broker. */
static int cmd_notify(const struct shell *sh, size_t argc, char **argv)
{
	char text[NOTIFY_TEXT_MAX + 1] = "";

	ARG_UNUSED(sh);

	for (size_t i = 1; i < argc; i++) {
		if (i > 1) {
			strncat(text, " ", sizeof(text) - strlen(text) - 1);
		}
		strncat(text, argv[i], sizeof(text) - strlen(text) - 1);
	}

	/* The shell runs on its own thread, so it has to take the LVGL lock. */
	lvgl_lock();
	on_notify(NULL, text);
	lvgl_unlock();

	return 0;
}
SHELL_CMD_ARG_REGISTER(notify, NULL, "Show a notification: notify <text>", cmd_notify, 2,
		       SHELL_OPT_ARG_CHECK_SKIP);
