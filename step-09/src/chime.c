#include "chime.h"

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/util.h>

#include "clock.h"
#include "haptic.h"

#define HOUR_MS (60U * 60U * 1000U)

/* No chime from 22:00 to 06:59: a watch worn at night shouldn't wake anyone. */
#define QUIET_FROM_HOUR 22
#define QUIET_UNTIL_HOUR 7

/*
 * The pattern, composed from the ROM effects: two clicks, a pause, a short
 * buzz. Unlike the single start-up click, so it can't be mistaken for it.
 */
static const uint8_t chime_pattern[] = {
	HAPTIC_DOUBLE_CLICK,
	HAPTIC_PAUSE(300),
	HAPTIC_BUZZ,
};

static void chime_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(chime_work, chime_work_cb);

static bool quiet_hour(int hour)
{
	return hour >= QUIET_FROM_HOUR || hour < QUIET_UNTIL_HOUR;
}

/* Milliseconds from now to the next full hour, at least 1. */
static uint32_t ms_to_next_hour(void)
{
	return HOUR_MS - clock_ms_of_day() % HOUR_MS;
}

static void chime_work_cb(struct k_work *work)
{
	struct clock_time now;

	ARG_UNUSED(work);

	/*
	 * Check the time again: if the clock was set in the meantime (step 10
	 * takes it from the network), this may not be a full hour any more.
	 * "Full hour" = the first 2 s of minute 0.
	 */
	clock_get(&now);
	if (now.minute == 0 && now.second < 2 && !quiet_hour(now.hour)) {
		(void)haptic_play_sequence(chime_pattern, ARRAY_SIZE(chime_pattern));
	}

	/* +1 s past an exact full hour, so the next one is an hour away, not 0 ms. */
	k_work_reschedule(&chime_work, K_MSEC(ms_to_next_hour() + 1000U));
}

void chime_init(void)
{
	k_work_reschedule(&chime_work, K_MSEC(ms_to_next_hour()));
}

/* "chime" plays the pattern now; "chime next" says when the next one is due. */
static int cmd_chime(const struct shell *sh, size_t argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "next") == 0) {
		const int64_t left_ms = k_ticks_to_ms_floor64(k_work_delayable_remaining_get(&chime_work));
		struct clock_time now;

		clock_get(&now);
		shell_print(sh, "now %02d:%02d:%02d, next chime check in %lld s", now.hour,
			    now.minute, now.second, left_ms / 1000);
		return 0;
	}
	if (argc > 1) {
		shell_error(sh, "usage: chime [next]");
		return -EINVAL;
	}

	const int ret = haptic_play_sequence(chime_pattern, ARRAY_SIZE(chime_pattern));

	if (ret < 0) {
		shell_error(sh, "chime failed: %d", ret);
		return ret;
	}
	shell_print(sh, "chime");
	return 0;
}
SHELL_CMD_ARG_REGISTER(chime, NULL, "Hourly chime: play it now, or 'chime next'", cmd_chime, 1, 1);
