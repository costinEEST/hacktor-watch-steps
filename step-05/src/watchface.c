#include "watchface.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include "clock.h"
#include "display.h"

/* Colours are 0xRRGGBB. */
#define COLOR_FG     lv_color_white()
#define COLOR_INFO   lv_color_hex(0xC0C0C0) /* date, battery, steps */
#define COLOR_MARK   lv_color_hex(0xFF0000) /* hour and minute markers */
#define COLOR_SECOND lv_color_hex(0xC80000) /* second hand, its marker, the hub */

/* The dial: distances from the screen centre and sizes, in pixels. */
#define TICK_RADIUS    115
#define TICK_MINOR     3 /* diameter of a minute dot */
#define TICK_MAJOR     9 /* diameter of an hour dot */
#define NUMERAL_RADIUS 92

/* A marker is a little wider than the dot it sits on, so that it covers it. */
#define MARKER_GROW 2

/* The hands: width, length from the centre to the tip, length of the short end. */
#define HOUR_HAND_WIDTH    7
#define HOUR_HAND_LENGTH   60
#define HOUR_HAND_TAIL     4
#define MINUTE_HAND_WIDTH  5 /* bonus: 3 -> 5, easier to see at a glance */
#define MINUTE_HAND_LENGTH 95
#define MINUTE_HAND_TAIL   4
#define SECOND_HAND_WIDTH  2
#define SECOND_HAND_LENGTH 100
#define SECOND_HAND_TAIL   18
#define HUB_DIAMETER       13
#define HUB_RING_DIAMETER  5

/* A hand is a small picture with a few transparent pixels around the shape. */
#define HAND_MARGIN 2
#define HAND_IMAGE_W(width)        ((width) + 2 * HAND_MARGIN)
#define HAND_IMAGE_H(length, tail) ((length) + (tail) + 2 * HAND_MARGIN)
#define HAND_BYTES(width, length, tail) \
	(HAND_IMAGE_W(width) * HAND_IMAGE_H(length, tail) * 4)

#define HANDS_PERIOD_MS 33   /* redraw the hands about 30 times per second */
#define INFO_PERIOD_MS  1000 /* everything else changes slowly */

/* Bonus: the time as digits below the centre, and a second hand that ticks. */
#define DIGITS_OFFSET_Y 46 /* pixels below the centre: the date's mirror image */
#define SECOND_TICKS    1  /* 1: jump once per second, like a quartz watch; 0: sweep */

static const char *const weekday_names[7] = {
	"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};
static const char *const month_names[12] = {
	"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

static lv_obj_t *hour_hand;
static lv_obj_t *minute_hand;
static lv_obj_t *second_hand;
static lv_image_dsc_t hour_image;
static lv_image_dsc_t minute_image;
static lv_image_dsc_t second_image;
static uint8_t hour_pixels[HAND_BYTES(HOUR_HAND_WIDTH, HOUR_HAND_LENGTH, HOUR_HAND_TAIL)];
static uint8_t minute_pixels[HAND_BYTES(MINUTE_HAND_WIDTH, MINUTE_HAND_LENGTH, MINUTE_HAND_TAIL)];
static uint8_t second_pixels[HAND_BYTES(SECOND_HAND_WIDTH, SECOND_HAND_LENGTH, SECOND_HAND_TAIL)];

static lv_obj_t *hour_marker;
static lv_obj_t *minute_marker;
static lv_obj_t *second_marker;
static int hour_marker_tick = -1;
static int minute_marker_tick = -1;
static int second_marker_tick = -1;

static lv_obj_t *date_label;
static int shown_day = -1;
/* Bonus: the digital time, and the minute it shows (-1: nothing yet). */
static lv_obj_t *digits_label;
static int shown_minute = -1;

/*
 * length * sin(angle), or length * cos(angle), rounded to whole pixels.
 * LVGL's integer trigonometry returns its results multiplied by 32768, so the
 * product is shifted back down by 15 bits. Adding half first makes it round.
 */
static int32_t scaled(int32_t length, int32_t trig)
{
	return (length * trig + LV_TRIGO_SIN_MAX / 2) >> LV_TRIGO_SHIFT;
}

/*
 * Put the centre of obj at `radius` pixels from the screen centre.
 * `angle` is in degrees, clockwise, 0 = 12 o'clock.
 */
static void place_polar(lv_obj_t *obj, int32_t radius, int32_t angle)
{
	const int32_t dx = scaled(radius, lv_trigo_sin(angle));
	const int32_t dy = -scaled(radius, lv_trigo_cos(angle));

	lv_obj_align(obj, LV_ALIGN_CENTER, dx, dy);
}

static lv_obj_t *create_dot(lv_obj_t *parent, int32_t diameter, lv_color_t color)
{
	lv_obj_t *dot = lv_obj_create(parent);

	/* A plain object without the default theme, shaped into a filled circle. */
	lv_obj_remove_style_all(dot);
	lv_obj_set_size(dot, diameter, diameter);
	lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(dot, color, 0);
	lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

	return dot;
}

static lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color,
			      const char *text)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_style_text_font(label, font, 0);
	lv_obj_set_style_text_color(label, color, 0);
	lv_label_set_text(label, text);

	return label;
}

static void create_dial(lv_obj_t *screen)
{
	static const char *const numerals[4] = {"12", "3", "6", "9"};

	/* 60 dots around the edge, a bigger one every five minutes. */
	for (int minute = 0; minute < 60; minute++) {
		const bool major = (minute % 5) == 0;
		lv_obj_t *dot = create_dot(screen, major ? TICK_MAJOR : TICK_MINOR, COLOR_FG);

		place_polar(dot, TICK_RADIUS, minute * 6);
	}

	/* 12, 3, 6 and 9, a quarter turn apart. */
	for (int i = 0; i < 4; i++) {
		place_polar(create_label(screen, &lv_font_montserrat_24, COLOR_FG, numerals[i]),
			    NUMERAL_RADIUS, i * 90);
	}
}

static void create_readouts(lv_obj_t *screen)
{
	date_label = create_label(screen, &lv_font_montserrat_14, COLOR_INFO, "");
	lv_obj_align(date_label, LV_ALIGN_CENTER, 0, -46);

	/* Bonus: created before the hands, so the hands pass over the digits, not under. */
	digits_label = create_label(screen, &lv_font_montserrat_24, COLOR_INFO, "");
	lv_obj_align(digits_label, LV_ALIGN_CENTER, 0, DIGITS_OFFSET_Y);
}

/*
 * Paint the shape of a hand into a picture: an upright bar with round ends,
 * in one colour, on a transparent background. Each pixel is tested in 4 x 4
 * places; pixels that the shape covers only partly become partly transparent.
 * This smooths the edges. All measures here are in eighths of a pixel.
 */
static void paint_hand(uint8_t *pixels, int32_t w, int32_t h, int32_t width, lv_color_t color)
{
	const int32_t radius = width * 4;
	const int32_t centre_x = w * 4;
	const int32_t top = HAND_MARGIN * 8 + radius;         /* centre of the upper round end */
	const int32_t bottom = (h - HAND_MARGIN) * 8 - radius; /* centre of the lower round end */

	for (int32_t y = 0; y < h; y++) {
		for (int32_t x = 0; x < w; x++) {
			uint8_t *pixel = &pixels[(y * w + x) * 4];
			int32_t covered = 0;

			for (int32_t sub = 0; sub < 16; sub++) {
				const int32_t px = x * 8 + 1 + 2 * (sub % 4);
				const int32_t py = y * 8 + 1 + 2 * (sub / 4);
				const int32_t dx = px - centre_x;
				const int32_t dy = (py < top) ? py - top
						 : (py > bottom) ? py - bottom : 0;

				if (dx * dx + dy * dy <= radius * radius) {
					covered++;
				}
			}

			/* LVGL's ARGB8888 format: blue, green, red, alpha. */
			pixel[0] = color.blue;
			pixel[1] = color.green;
			pixel[2] = color.red;
			pixel[3] = (uint8_t)(covered * 255 / 16);
		}
	}
}

/*
 * A hand is a picture of an upright bar. LVGL turns the picture around a
 * pivot point, which we put on the centre of the screen.
 */
static lv_obj_t *create_hand(lv_obj_t *screen, lv_image_dsc_t *image, uint8_t *pixels,
			     int32_t width, int32_t length, int32_t tail, lv_color_t color)
{
	const int32_t w = HAND_IMAGE_W(width);
	const int32_t h = HAND_IMAGE_H(length, tail);
	const int32_t pivot_x = w / 2;
	const int32_t pivot_y = HAND_MARGIN + length;
	lv_obj_t *hand;

	paint_hand(pixels, w, h, width, color);

	image->header.magic = LV_IMAGE_HEADER_MAGIC;
	image->header.cf = LV_COLOR_FORMAT_ARGB8888;
	image->header.w = w;
	image->header.h = h;
	image->header.stride = w * 4;
	image->data = pixels;
	image->data_size = w * h * 4;

	hand = lv_image_create(screen);
	lv_image_set_src(hand, image);
	lv_image_set_pivot(hand, pivot_x, pivot_y);
	lv_obj_set_pos(hand, SCREEN_CENTER - pivot_x, SCREEN_CENTER - pivot_y);

	return hand;
}

static void create_hands(lv_obj_t *screen)
{
	lv_obj_t *ring;

	/* Objects created later are drawn on top of earlier ones. */
	minute_marker = create_dot(screen, TICK_MINOR, COLOR_MARK);
	hour_marker = create_dot(screen, TICK_MAJOR, COLOR_MARK);
	second_marker = create_dot(screen, TICK_MINOR, COLOR_SECOND);

	hour_hand = create_hand(screen, &hour_image, hour_pixels, HOUR_HAND_WIDTH,
				HOUR_HAND_LENGTH, HOUR_HAND_TAIL, COLOR_FG);
	minute_hand = create_hand(screen, &minute_image, minute_pixels, MINUTE_HAND_WIDTH,
				  MINUTE_HAND_LENGTH, MINUTE_HAND_TAIL, COLOR_FG);
	second_hand = create_hand(screen, &second_image, second_pixels, SECOND_HAND_WIDTH,
				  SECOND_HAND_LENGTH, SECOND_HAND_TAIL, COLOR_SECOND);

	/* The hub covers the spot where the hands meet: a red disc with a black ring. */
	lv_obj_center(create_dot(screen, HUB_DIAMETER, COLOR_SECOND));
	ring = create_dot(screen, HUB_RING_DIAMETER, COLOR_SECOND);
	lv_obj_set_style_border_width(ring, 1, 0);
	lv_obj_set_style_border_color(ring, lv_color_black(), 0);
	lv_obj_center(ring);
}

/*
 * Move a marker to tick number `tick` (0..59), unless it is already there.
 * A marker takes the size of the dot it lands on, plus a bit, to cover it.
 */
static void set_marker(lv_obj_t *marker, int *shown_tick, int tick)
{
	const int32_t diameter = ((tick % 5) == 0 ? TICK_MAJOR : TICK_MINOR) + MARKER_GROW;

	if (*shown_tick == tick) {
		return;
	}
	*shown_tick = tick;

	lv_obj_set_size(marker, diameter, diameter);
	place_polar(marker, TICK_RADIUS, tick * 6);
}

static void update_hands(void)
{
	/* Milliseconds since midnight, 0..86399999. */
	const uint32_t ms = clock_ms_of_day();

	/*
	 * TODO 5.1 (done): three angles in tenths of a degree (3600 = a full turn).
	 * Each is "how far into the hand's turn" times 3600 / (length of the turn),
	 * with the fraction simplified so the product stays far below 2^32:
	 *   second: 3600 / 60000    = 3 / 50   (largest product 59999 * 3)
	 *   minute: 3600 / 3600000  = 1 / 1000
	 *   hour:   3600 / 43200000 = 1 / 12000
	 */
#if SECOND_TICKS
	/* Bonus: whole seconds only, 60 tenths of a degree (6 degrees) each. */
	const int32_t second_angle = (int32_t)((ms % 60000U) / 1000U * 60U);
#else
	const int32_t second_angle = (int32_t)((ms % 60000U) * 3U / 50U);
#endif
	const int32_t minute_angle = (int32_t)((ms % 3600000U) / 1000U);
	const int32_t hour_angle = (int32_t)((ms % 43200000U) / 12000U);

	/* LVGL only redraws a hand if its angle really changed. */
	lv_image_set_rotation(hour_hand, hour_angle);
	lv_image_set_rotation(minute_hand, minute_angle);
	lv_image_set_rotation(second_hand, second_angle);

	/* The markers jump from dot to dot: one dot every 6 degrees. */
	set_marker(minute_marker, &minute_marker_tick, minute_angle / 60);
	set_marker(hour_marker, &hour_marker_tick, (hour_angle / 300) * 5);
	set_marker(second_marker, &second_marker_tick, second_angle / 60);
}

static void update_date(void)
{
	struct clock_time now;

	clock_get(&now);
	if (now.day == shown_day) {
		return;
	}
	shown_day = now.day;

	/* TODO 5.3 (done): the date, e.g. "Sat 12 Dec". month is 1..12, the array 0..11. */
	lv_label_set_text_fmt(date_label, "%s %d %s", weekday_names[now.wday], now.day,
			      month_names[now.month - 1]);
}

/* Bonus: "13:35" below the centre, rewritten only when the minute changes. */
static void update_digits(void)
{
	struct clock_time now;

	clock_get(&now);
	if (now.minute == shown_minute) {
		return;
	}
	shown_minute = now.minute;

	lv_label_set_text_fmt(digits_label, "%02d:%02d", now.hour, now.minute);
}

/* LVGL timers run on the UI thread, so they may call LVGL freely. */
static void hands_timer_cb(lv_timer_t *timer)
{
	ARG_UNUSED(timer);

	update_hands();
}

static void info_timer_cb(lv_timer_t *timer)
{
	ARG_UNUSED(timer);

	update_date();
	update_digits();
}

void watchface_update(void)
{
	update_hands();
	update_date();
	update_digits();
}

void watchface_create(void)
{
	lv_obj_t *screen = lv_screen_active();

	lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

	create_dial(screen);
	create_readouts(screen);
	create_hands(screen);
	watchface_update();

	/* TODO 5.2 (done): keep time passing, like two setInterval() calls. */
	lv_timer_create(hands_timer_cb, HANDS_PERIOD_MS, NULL);
	lv_timer_create(info_timer_cb, INFO_PERIOD_MS, NULL);
}
