/*
 * Display: the power rail, the GC9A01 panel, LVGL and the UI thread.
 */

#ifndef HACKTOR_DISPLAY_H_
#define HACKTOR_DISPLAY_H_

#include <stdbool.h>

#include <lvgl.h>
#include <lvgl_zephyr.h>

/* The panel is a 240x240 circle. */
#define SCREEN_SIZE   240
#define SCREEN_CENTER (SCREEN_SIZE / 2)

/*
 * Switch on the 3V3_2 rail, start the panel driver and LVGL. The backlight
 * stays off. Call this before any other driver on that rail (touch, haptics)
 * and before any LVGL function.
 */
int display_init(void);

/*
 * Start the UI thread, which runs LVGL from now on.
 *
 * LVGL is not thread-safe. Before display_start() only main() touches it, so
 * no locking is needed. After it, code that does not run on the UI thread has
 * to wrap its LVGL calls in lvgl_lock() / lvgl_unlock(), or hand them over
 * with ui_call(). LVGL timers and event callbacks already run on the UI thread.
 */
void display_start(void);

/* Panel and backlight on / off. The rail stays up in both cases. */
int display_wake(void);
void display_sleep(void);
bool display_is_on(void);

/*
 * Run fn(arg) on the UI thread, with the LVGL lock held. Safe to call from
 * any thread. Returns 0, or a negative errno if the queue is full.
 */
typedef void (*ui_fn_t)(void *arg);
int ui_call(ui_fn_t fn, void *arg);

#endif /* HACKTOR_DISPLAY_H_ */
