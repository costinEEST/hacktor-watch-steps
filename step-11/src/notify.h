/*
 * Notification popup: a text that covers the watch face for a few seconds.
 */

#ifndef HACKTOR_NOTIFY_H_
#define HACKTOR_NOTIFY_H_

#define NOTIFY_TEXT_MAX 64
#define NOTIFY_SHOW_MS  6000

/* Build the (hidden) popup. Needs LVGL: call after display_init(). */
void notify_init(void);

/*
 * Show text for NOTIFY_SHOW_MS, or until the screen is tapped. Characters
 * the fonts cannot draw are replaced by '?'. Runs on the UI thread, or under
 * lvgl_lock().
 */
void notify_show(const char *text);

/*
 * Bonus (step 10): call fn(text) when the popup is tapped, before it closes;
 * text is the message shown. fn runs on the UI thread. NULL: no callback.
 */
typedef void (*notify_tap_fn)(const char *text);
void notify_set_tap_handler(notify_tap_fn fn);

#endif /* HACKTOR_NOTIFY_H_ */
