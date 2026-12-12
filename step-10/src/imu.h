/*
 * IMU: LSM6DSL accelerometer. The chip computes two things by itself:
 * the step count and a "the wrist moved" wake-up interrupt.
 */

#ifndef HACKTOR_IMU_H_
#define HACKTOR_IMU_H_

#include <stdbool.h>
#include <stdint.h>

/* Find the chip and switch its features on. */
int imu_init(void);

/* Steps counted by the chip since imu_init() or the last imu_reset_steps(). */
int imu_read_steps(uint16_t *steps);
int imu_reset_steps(void);

/*
 * Call after the IMU interrupt line fired. Reads the wake-up source register
 * and returns true if this counts as a new wrist movement (not a repeat within
 * the cooldown time).
 */
bool imu_wake_event(void);

/* Change how hard the wrist has to move: 1 (very sensitive) .. 63. */
int imu_set_wake_threshold(uint8_t threshold);

/* Bonus: read the threshold back from the chip (1 .. 63, x 31.25 mg). */
int imu_get_wake_threshold(uint8_t *threshold);

/*
 * Bonus, for tuning: since start-up, how often the IMU interrupt fired (a
 * movement over the threshold) and how many of those counted as a wake (not
 * within the cooldown). Counted whether the display was on or off.
 */
void imu_wake_stats(uint32_t *movements, uint32_t *wakes);

/* Bonus: a step is roughly 0.7 m (the guide's figure; it varies with height and pace). */
#define STEP_LENGTH_CM 70

/* Bonus: the distance in metres. 32 bits: 65535 steps * 70 cm overflows 16. */
static inline uint32_t imu_steps_to_m(uint16_t steps)
{
	return (uint32_t)steps * STEP_LENGTH_CM / 100;
}

#endif /* HACKTOR_IMU_H_ */
