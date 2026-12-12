/*
 * Battery: MAX17048 fuel gauge (I2C) and the charger status pin.
 */

#ifndef HACKTOR_BATTERY_H_
#define HACKTOR_BATTERY_H_

#include <stdbool.h>
#include <stdint.h>

/* Call after display_init(): the I2C pull-ups sit on the 3V3_2 rail. */
int battery_init(void);

/* Ask the fuel gauge for the state of charge, 0..100. */
int battery_read_percent(uint8_t *percent);

/* True while the charger is charging the battery. */
bool battery_is_charging(void);

/* Bonus: the battery voltage in millivolts. 0 or a negative error code. */
int battery_read_voltage_mv(int *mv);

/* Bonus: true while the shell command "battery_test" overrides the level. */
bool battery_is_test(void);

#endif /* HACKTOR_BATTERY_H_ */
