/*
 * Watch face: analog dial, hands, date, battery, steps.
 */

#ifndef HACKTOR_WATCHFACE_H_
#define HACKTOR_WATCHFACE_H_

/* Build the face on the active screen. Needs LVGL: call after display_init(). */
void watchface_create(void);

/* Redraw hands and readings now. Runs on the UI thread, or under lvgl_lock(). */
void watchface_update(void);

#endif /* HACKTOR_WATCHFACE_H_ */
