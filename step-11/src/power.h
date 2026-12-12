/*
 * Power: decides when the display is on.
 *
 * The display goes dark after DISPLAY_TIMEOUT_MS without activity and comes
 * back when the BOOT button is pressed, the screen is touched, the wrist
 * moves, or some code calls power_wake().
 */

#ifndef HACKTOR_POWER_H_
#define HACKTOR_POWER_H_

#include <stdint.h>

/* Turn the display on, or keep it on for another timeout. Any thread. */
void power_wake(void);

/* Like power_wake(), and keep the display on for at least ms from now. */
void power_stay_awake(uint32_t ms);

/* The power loop. main() ends here; it never returns. */
void power_run(void);

#endif /* HACKTOR_POWER_H_ */
