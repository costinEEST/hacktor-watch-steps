#include "imu.h"

#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

/*
 * Register addresses and bits, from the LSM6DSL datasheet (section 9).
 * https://www.st.com/resource/en/datasheet/lsm6dsl.pdf
 */
#define REG_WHO_AM_I       0x0F
#define REG_CTRL1_XL       0x10
#define REG_CTRL3_C        0x12
#define REG_CTRL10_C       0x19
#define REG_STEP_COUNTER_L 0x4B /* followed by STEP_COUNTER_H at 0x4C */

#define WHO_AM_I_LSM6DSL  0x6A
#define CTRL1_XL_104HZ_2G 0x40   /* accelerometer on: 104 Hz, +-2 g */
#define CTRL3_C_BDU       BIT(6) /* do not update a value while it is being read */
#define CTRL3_C_IF_INC    BIT(2) /* auto-increment the address on multi-byte reads */
#define CTRL10_C_PEDO_EN  BIT(4)
#define CTRL10_C_FUNC_EN  BIT(2)
#define CTRL10_C_PEDO_RST BIT(1)

/* Bus and address come from the "imu" node in app.overlay. */
static const struct i2c_dt_spec imu = I2C_DT_SPEC_GET(DT_NODELABEL(imu));

static bool ready;

int imu_reset_steps(void)
{
	int ret;

	if (!ready) {
		return -ENODEV;
	}

	/* Pulse the reset bit, then go back to normal counting. */
	ret = i2c_reg_write_byte_dt(&imu, REG_CTRL10_C,
				    CTRL10_C_FUNC_EN | CTRL10_C_PEDO_EN | CTRL10_C_PEDO_RST);
	if (ret < 0) {
		return ret;
	}

	return i2c_reg_write_byte_dt(&imu, REG_CTRL10_C, CTRL10_C_FUNC_EN | CTRL10_C_PEDO_EN);
}

int imu_init(void)
{
	/* Each line: write `value` to register `reg`. */
	static const struct {
		uint8_t reg;
		uint8_t value;
	} setup[] = {
		{REG_CTRL3_C, CTRL3_C_BDU | CTRL3_C_IF_INC},
		/* TODO 7.2 (done): the accelerometer first, then the pedometer that uses it. */
		{REG_CTRL1_XL, CTRL1_XL_104HZ_2G},
		{REG_CTRL10_C, CTRL10_C_FUNC_EN | CTRL10_C_PEDO_EN},
	};
	uint8_t id = 0;
	int ret;

	if (!i2c_is_ready_dt(&imu)) {
		printk("imu: I2C bus is not ready\n");
		return -ENODEV;
	}

	/* TODO 7.1 (done): is a chip there, and is it the one we expect? */
	ret = i2c_reg_read_byte_dt(&imu, REG_WHO_AM_I, &id);
	if (ret < 0) {
		printk("imu: no answer at 0x%02x: %d\n", imu.addr, ret);
		return ret;
	}
	if (id != WHO_AM_I_LSM6DSL) {
		printk("imu: WHO_AM_I is 0x%02x, expected 0x%02x\n", id, WHO_AM_I_LSM6DSL);
		return -ENODEV;
	}

	for (size_t i = 0; i < ARRAY_SIZE(setup); i++) {
		ret = i2c_reg_write_byte_dt(&imu, setup[i].reg, setup[i].value);
		if (ret < 0) {
			printk("imu: write to 0x%02x failed: %d\n", setup[i].reg, ret);
			return ret;
		}
	}

	ready = true;
	/*
	 * Fix (found in the step 7 bonus): reset the count only once the
	 * accelerometer is running. Reset right after switching it on, the
	 * counter sometimes stayed at 0 while walking until a later reset
	 * (steps_reset) made it count. 100 ms = a few cycles of the embedded
	 * functions, which run at 26 Hz.
	 */
	k_msleep(100);
	(void)imu_reset_steps();

	printk("imu: LSM6DSL ready (WHO_AM_I 0x%02x)\n", id);
	return 0;
}

int imu_read_steps(uint16_t *steps)
{
	uint8_t raw[2];
	int ret;

	if (!ready) {
		return -ENODEV;
	}

	/*
	 * TODO 7.3 (done): both bytes in one transaction, so they belong to the same
	 * count (CTRL3_C's BDU holds the pair still while it's read), low byte first.
	 */
	ret = i2c_burst_read_dt(&imu, REG_STEP_COUNTER_L, raw, sizeof(raw));
	if (ret < 0) {
		return ret;
	}
	*steps = sys_get_le16(raw);
	return 0;
}
