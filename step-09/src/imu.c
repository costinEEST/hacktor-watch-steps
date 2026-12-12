#include "imu.h"

#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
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
#define REG_WAKE_UP_SRC    0x1B
#define REG_STEP_COUNTER_L 0x4B /* followed by STEP_COUNTER_H at 0x4C */
#define REG_TAP_CFG        0x58
#define REG_WAKE_UP_THS    0x5B
#define REG_WAKE_UP_DUR    0x5C
#define REG_MD1_CFG        0x5E
#define REG_MD2_CFG        0x5F

#define WHO_AM_I_LSM6DSL  0x6A
#define CTRL1_XL_104HZ_2G 0x40   /* accelerometer on: 104 Hz, +-2 g */
#define CTRL3_C_BDU       BIT(6) /* do not update a value while it is being read */
#define CTRL3_C_IF_INC    BIT(2) /* auto-increment the address on multi-byte reads */
#define CTRL10_C_PEDO_EN  BIT(4)
#define CTRL10_C_FUNC_EN  BIT(2)
#define CTRL10_C_PEDO_RST BIT(1)
#define TAP_CFG_INT_EN    BIT(7) /* enable the wake-up / tap / tilt interrupts */
#define MD_CFG_INT_WU     BIT(5) /* route the wake-up event to this INT pin */

#define WAKE_THRESHOLD_DEFAULT 0x06 /* x 31 mg at +-2 g. Lower = more sensitive. */
#define WAKE_COOLDOWN_MS       2000

/* Bus and address come from the "imu" node in app.overlay. */
static const struct i2c_dt_spec imu = I2C_DT_SPEC_GET(DT_NODELABEL(imu));

static bool ready;
static int64_t last_wake_ms = -WAKE_COOLDOWN_MS;

/* Bonus: counters for imu_wake_stats(). The main thread writes, the shell reads. */
static atomic_t movement_count;
static atomic_t wake_count;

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

int imu_set_wake_threshold(uint8_t threshold)
{
	if (!ready) {
		return -ENODEV;
	}

	return i2c_reg_write_byte_dt(&imu, REG_WAKE_UP_THS, threshold & 0x3F);
}

int imu_get_wake_threshold(uint8_t *threshold)
{
	uint8_t value;
	int ret;

	if (!ready) {
		return -ENODEV;
	}
	ret = i2c_reg_read_byte_dt(&imu, REG_WAKE_UP_THS, &value);
	if (ret < 0) {
		return ret;
	}
	*threshold = value & 0x3F; /* bits 5..0; the two above are other settings */
	return 0;
}

void imu_wake_stats(uint32_t *movements, uint32_t *wakes)
{
	*movements = (uint32_t)atomic_get(&movement_count);
	*wakes = (uint32_t)atomic_get(&wake_count);
}

int imu_init(void)
{
	/* Each line: write `value` to register `reg`. */
	static const struct {
		uint8_t reg;
		uint8_t value;
	} setup[] = {
		{REG_CTRL3_C, CTRL3_C_BDU | CTRL3_C_IF_INC},
		{REG_CTRL1_XL, CTRL1_XL_104HZ_2G},
		/* Step counter, computed inside the chip. */
		{REG_CTRL10_C, CTRL10_C_FUNC_EN | CTRL10_C_PEDO_EN},
		/* Wake-up interrupt on both INT pins when the wrist moves. */
		{REG_TAP_CFG, TAP_CFG_INT_EN},
		{REG_WAKE_UP_THS, WAKE_THRESHOLD_DEFAULT},
		{REG_WAKE_UP_DUR, 0x00},
		{REG_MD1_CFG, MD_CFG_INT_WU},
		{REG_MD2_CFG, MD_CFG_INT_WU},
	};
	uint8_t id = 0;
	int ret;

	if (!i2c_is_ready_dt(&imu)) {
		printk("imu: I2C bus is not ready\n");
		return -ENODEV;
	}

	/* Every I2C chip has an identity register. Check we talk to the right one. */
	ret = i2c_reg_read_byte_dt(&imu, REG_WHO_AM_I, &id);
	if (ret < 0) {
		printk("imu: no answer at 0x%02x: %d\n", imu.addr, ret);
		return ret;
	}
	if (id != WHO_AM_I_LSM6DSL) {
		printk("imu: unexpected WHO_AM_I 0x%02x\n", id);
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

	/*
	 * Reading the source register clears an interrupt that is already pending.
	 * Fix: into its own variable; into `id` it made the line below print the
	 * wake-up source as "WHO_AM_I 0x00".
	 */
	uint8_t wake_src;

	(void)i2c_reg_read_byte_dt(&imu, REG_WAKE_UP_SRC, &wake_src);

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

	/* Two registers, low byte first. */
	ret = i2c_burst_read_dt(&imu, REG_STEP_COUNTER_L, raw, sizeof(raw));
	if (ret < 0) {
		return ret;
	}

	*steps = sys_get_le16(raw);
	return 0;
}

bool imu_wake_event(void)
{
	const int64_t now_ms = k_uptime_get();
	uint8_t source;

	if (!ready) {
		return false;
	}

	/* Reading the register also re-arms the interrupt. */
	(void)i2c_reg_read_byte_dt(&imu, REG_WAKE_UP_SRC, &source);
	atomic_inc(&movement_count); /* bonus */

	if ((now_ms - last_wake_ms) < WAKE_COOLDOWN_MS) {
		return false;
	}

	last_wake_ms = now_ms;
	atomic_inc(&wake_count); /* bonus */
	return true;
}
