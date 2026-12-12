#include "notify.h"

#include <string.h>

#include <zephyr/sys/util.h>

#include "display.h"

#define POPUP_BG     lv_color_hex(0x10202C)
#define POPUP_BORDER lv_color_hex(0x35B6FF)
#define SHORT_TEXT   24 /* up to this many characters use the large font */

static lv_obj_t *popup;
static lv_obj_t *text_label;
static lv_timer_t *hide_timer;
static notify_tap_fn tap_fn; /* bonus: who wants to know about a tap */

static void hide_popup(void)
{
	lv_obj_add_flag(popup, LV_OBJ_FLAG_HIDDEN);
	lv_timer_pause(hide_timer);
}

static void hide_timer_cb(lv_timer_t *timer)
{
	ARG_UNUSED(timer);

	hide_popup();
}

static void popup_clicked_cb(lv_event_t *event)
{
	ARG_UNUSED(event);

	if (tap_fn != NULL) { /* bonus: tell the app, with the text that was shown */
		tap_fn(lv_label_get_text(text_label));
	}
	hide_popup();
}

void notify_set_tap_handler(notify_tap_fn fn)
{
	tap_fn = fn;
}

void notify_init(void)
{
	lv_obj_t *bell;

	/* The top layer is drawn above the active screen, so above the watch face. */
	popup = lv_obj_create(lv_layer_top());
	lv_obj_remove_style_all(popup);
	lv_obj_set_size(popup, SCREEN_SIZE, SCREEN_SIZE);
	lv_obj_set_style_radius(popup, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(popup, POPUP_BG, 0);
	lv_obj_set_style_bg_opa(popup, LV_OPA_COVER, 0);
	lv_obj_set_style_border_color(popup, POPUP_BORDER, 0);
	lv_obj_set_style_border_width(popup, 4, 0);
	lv_obj_add_flag(popup, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_remove_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_add_event_cb(popup, popup_clicked_cb, LV_EVENT_CLICKED, NULL);

	bell = lv_label_create(popup);
	lv_obj_set_style_text_font(bell, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(bell, POPUP_BORDER, 0);
	lv_label_set_text(bell, LV_SYMBOL_BELL);
	lv_obj_align(bell, LV_ALIGN_TOP_MID, 0, 30);

	text_label = lv_label_create(popup);
	lv_obj_set_width(text_label, 180);
	lv_label_set_long_mode(text_label, LV_LABEL_LONG_MODE_WRAP);
	lv_obj_set_style_text_align(text_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_color(text_label, lv_color_white(), 0);
	lv_obj_align(text_label, LV_ALIGN_CENTER, 0, 10);

	hide_timer = lv_timer_create(hide_timer_cb, NOTIFY_SHOW_MS, NULL);
	hide_popup();
}

void notify_show(const char *text)
{
	char clean[NOTIFY_TEXT_MAX + 1];
	size_t len = 0;

	/* Keep printable ASCII only: the built-in fonts have nothing else. */
	for (; text[len] != '\0' && len < NOTIFY_TEXT_MAX; len++) {
		const char c = text[len];

		clean[len] = (c >= ' ' && c <= '~') ? c : '?';
	}
	clean[len] = '\0';

	lv_obj_set_style_text_font(text_label,
				   len <= SHORT_TEXT ? &lv_font_montserrat_20
						     : &lv_font_montserrat_14, 0);
	lv_label_set_text(text_label, clean);

	lv_obj_remove_flag(popup, LV_OBJ_FLAG_HIDDEN);
	lv_obj_move_foreground(popup);
	lv_timer_reset(hide_timer);
	lv_timer_resume(hide_timer);
}
