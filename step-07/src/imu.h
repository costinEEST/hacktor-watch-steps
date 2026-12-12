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

/* Bonus: a step is roughly 0.7 m (the guide's figure; it varies with height and pace). */
#define STEP_LENGTH_CM 70

/* Bonus: the distance in metres. 32 bits: 65535 steps * 70 cm overflows 16. */
static inline uint32_t imu_steps_to_m(uint16_t steps)
{
	return (uint32_t)steps * STEP_LENGTH_CM / 100;
}

#endif /* HACKTOR_IMU_H_ */
