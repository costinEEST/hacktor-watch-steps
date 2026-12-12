#include "haptic.h"

#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/haptics.h>
#include <zephyr/drivers/haptics/drv2605.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

/* Control3 register: drive the ERM motor open-loop (no back-EMF feedback). */
#define REG_CONTROL3        0x1D
#define CONTROL3_ERM_OPEN   BIT(5)
#define CONTROL3_RTP_FORMAT BIT(3)

static const struct device *const haptic = DEVICE_DT_GET(DT_NODELABEL(haptic));
static const struct i2c_dt_spec haptic_i2c = I2C_DT_SPEC_GET(DT_NODELABEL(haptic));

static K_MUTEX_DEFINE(haptic_lock);
static bool ready;

int haptic_init(void)
{
	int ret;

	/* Deferred-init device on the 3V3_2 rail: start its driver now. */
	ret = device_init(haptic);
	if (ret < 0 && ret != -EALREADY) {
		printk("haptic: driver init failed: %d\n", ret);
		return ret;
	}
	if (!device_is_ready(haptic)) {
		printk("haptic: device is not ready\n");
		return -ENODEV;
	}

	ret = i2c_reg_update_byte_dt(&haptic_i2c, REG_CONTROL3,
				     CONTROL3_ERM_OPEN | CONTROL3_RTP_FORMAT, CONTROL3_ERM_OPEN);
	if (ret < 0) {
		printk("haptic: motor setup failed: %d\n", ret);
		return ret;
	}

	ready = true;
	return 0;
}

int haptic_stop(void)
{
	if (!ready) {
		return -ENODEV;
	}

	return haptics_stop_output(haptic);
}

int haptic_play_sequence(const uint8_t *sequence, size_t count)
{
	struct drv2605_rom_data rom = {
		.trigger = DRV2605_MODE_INTERNAL_TRIGGER,
		.library = DRV2605_LIBRARY_TS2200_A,
	};
	union drv2605_config_data config = {.rom_data = &rom};
	int ret;

	if (!ready) {
		return -ENODEV;
	}
	if (count == 0 || count > HAPTIC_SEQUENCE_MAX) {
		return -EINVAL;
	}

	/* Unused slots stay 0, which ends the sequence. */
	memcpy(rom.seq_regs, sequence, count);

	/* The UI thread and the shell can both ask for a buzz. One at a time. */
	k_mutex_lock(&haptic_lock, K_FOREVER);
	/*
	 * TODO 9.4 (done): stop what's playing, load our list of effects, go. If
	 * loading fails, don't start: the chip would replay the previous list.
	 */
	(void)haptics_stop_output(haptic);
	ret = drv2605_haptic_config(haptic, DRV2605_HAPTICS_SOURCE_ROM, &config);
	if (ret == 0) {
		ret = haptics_start_output(haptic);
	}
	k_mutex_unlock(&haptic_lock);

	return ret;
}

int haptic_play(uint8_t effect)
{
	if (effect == 0 || effect > HAPTIC_EFFECT_MAX) {
		return -EINVAL;
	}

	return haptic_play_sequence(&effect, 1);
}

/* Shell: "buzz" plays the default effect, "buzz 47" plays effect 47. */
static int cmd_buzz(const struct shell *sh, size_t argc, char **argv)
{
	const int effect = (argc > 1) ? atoi(argv[1]) : HAPTIC_BUZZ;
	int ret;

	if (effect < 1 || effect > HAPTIC_EFFECT_MAX) {
		shell_error(sh, "effect must be 1..%d", HAPTIC_EFFECT_MAX);
		return -EINVAL;
	}

	ret = haptic_play((uint8_t)effect);
	if (ret < 0) {
		shell_error(sh, "buzz failed: %d", ret);
		return ret;
	}

	shell_print(sh, "effect %d", effect);
	return 0;
}
SHELL_CMD_ARG_REGISTER(buzz, NULL, "Vibrate: buzz [effect 1..123]", cmd_buzz, 1, 1);
