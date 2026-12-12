/*
 * Bonus (step 9): a vibration on every full hour, so the time can be felt
 * without looking at the watch. Driven by a kernel work item, not by an LVGL
 * timer: those don't run while the display is dark.
 */

#ifndef HACKTOR_CHIME_H_
#define HACKTOR_CHIME_H_

/* Schedule the first chime. Call after clock_init() and haptic_init(). */
void chime_init(void);

#endif /* HACKTOR_CHIME_H_ */
