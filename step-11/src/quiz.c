#include "quiz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "display.h"
#include "haptic.h"
#include "net.h"
#include "power.h"

#define MAX_OPTIONS    4
#define QUADRANT_GAP   4
#define QUADRANT_SIZE  (SCREEN_CENTER - QUADRANT_GAP / 2)
#define TICK_MS        50
#define RESULT_WAIT_MS 8000 /* after time is up, how long to wait for the verdict */
#define RESULT_SHOW_MS 5000
#define END_SHOW_MS    8000

#define COLOR_CORRECT lv_color_hex(0x1E9E3E)
#define COLOR_WRONG   lv_color_hex(0xC02030)
#define COLOR_NEUTRAL lv_color_hex(0x202020)

/* The projector shows the same colours in the same places. */
static const uint32_t option_colors[MAX_OPTIONS] = {
	0xD7263D, /* A: red, top left */
	0x1B6CE0, /* B: blue, top right */
	0xF2A900, /* C: amber, bottom left */
	0x2BA84A, /* D: green, bottom right */
};

enum quiz_state {
	QUIZ_IDLE,     /* watch face */
	QUIZ_QUESTION, /* quadrants shown, waiting for a tap */
	QUIZ_ANSWERED, /* tapped, waiting for the verdict */
	QUIZ_CLOSED,   /* time is up, waiting for the verdict */
	QUIZ_BANNER,   /* showing the verdict or the winner */
};

static enum quiz_state state = QUIZ_IDLE;
static int question_id;
static int option_count;
static int32_t time_limit_ms;
static int64_t question_shown_ms;
static int64_t state_until_ms;

static lv_obj_t *panel;
static lv_obj_t *quadrants[MAX_OPTIONS];
static lv_obj_t *ring;
static lv_obj_t *banner;
static lv_timer_t *tick_timer;

static char answer_topic[48];
static char result_topic[48];

static void quiz_hide(void)
{
	state = QUIZ_IDLE;
	lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
	lv_timer_pause(tick_timer);
}

static void show_banner(lv_color_t background, const char *text, uint32_t show_ms)
{
	for (int i = 0; i < MAX_OPTIONS; i++) {
		lv_obj_add_flag(quadrants[i], LV_OBJ_FLAG_HIDDEN);
	}
	lv_obj_add_flag(ring, LV_OBJ_FLAG_HIDDEN);

	lv_obj_set_style_bg_color(panel, background, 0);
	lv_label_set_text(banner, text);
	lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
	lv_obj_remove_flag(panel, LV_OBJ_FLAG_HIDDEN);
	lv_obj_move_foreground(panel);

	state = QUIZ_BANNER;
	state_until_ms = k_uptime_get() + show_ms;
	lv_timer_resume(tick_timer);
	power_stay_awake(show_ms + 1000);
}

static void show_question(int qid, int options, int32_t limit_ms)
{
	question_id = qid;
	option_count = options;
	time_limit_ms = limit_ms;

	for (int i = 0; i < MAX_OPTIONS; i++) {
		lv_obj_set_style_bg_opa(quadrants[i], LV_OPA_COVER, 0);
		if (i < options) {
			lv_obj_remove_flag(quadrants[i], LV_OBJ_FLAG_HIDDEN);
		} else {
			lv_obj_add_flag(quadrants[i], LV_OBJ_FLAG_HIDDEN);
		}
	}

	lv_obj_set_style_bg_color(panel, lv_color_black(), 0);
	lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
	lv_arc_set_value(ring, 100);
	lv_obj_remove_flag(ring, LV_OBJ_FLAG_HIDDEN);
	lv_obj_remove_flag(panel, LV_OBJ_FLAG_HIDDEN);
	lv_obj_move_foreground(panel);

	/* The reaction time is measured on the watch, from this moment. */
	question_shown_ms = k_uptime_get();
	state = QUIZ_QUESTION;
	lv_timer_resume(tick_timer);

	power_stay_awake(limit_ms + RESULT_WAIT_MS);
	(void)haptic_play(HAPTIC_CLICK);
}

/* The finger touched the quiz screen. */
static void panel_pressed_cb(lv_event_t *event)
{
	lv_point_t point;
	char payload[40];
	int choice;

	ARG_UNUSED(event);

	if (state != QUIZ_QUESTION) {
		return;
	}

	/*
	 * TODO 11.2 (done): right half adds 1, bottom half adds 2, so
	 *        A | B        0 | 1
	 *        C | D        2 | 3
	 * Like event.clientX/clientY against the middle of the element. A tap
	 * on a quadrant that isn't offered (a 2-option question) is ignored.
	 */
	lv_indev_get_point(lv_indev_active(), &point);
	choice = (point.x >= SCREEN_CENTER ? 1 : 0) + (point.y >= SCREEN_CENTER ? 2 : 0);
	if (choice >= option_count) {
		return;
	}

	const int64_t reaction_ms = k_uptime_get() - question_shown_ms;

	snprintk(payload, sizeof(payload), "%d %d %lld", question_id, choice,
		 (long long)reaction_ms);
	(void)net_publish(answer_topic, payload, NET_QOS_1);
	printk("quiz: answered %c in %lld ms\n", 'A' + choice, (long long)reaction_ms);

	/* Lock the answer in: fade the other quadrants. */
	for (int i = 0; i < option_count; i++) {
		if (i != choice) {
			lv_obj_set_style_bg_opa(quadrants[i], LV_OPA_20, 0);
		}
	}
	state = QUIZ_ANSWERED;
	(void)haptic_play(HAPTIC_CLICK);
}

static void tick_timer_cb(lv_timer_t *timer)
{
	const int64_t now_ms = k_uptime_get();

	ARG_UNUSED(timer);

	switch (state) {
	case QUIZ_QUESTION:
	case QUIZ_ANSWERED: {
		const int64_t left_ms = time_limit_ms - (now_ms - question_shown_ms);

		lv_arc_set_value(ring, (int32_t)(MAX(left_ms, 0) * 100 / time_limit_ms));
		if (left_ms > 0) {
			break;
		}
		if (state == QUIZ_QUESTION) {
			show_banner(COLOR_NEUTRAL, "Time's up", RESULT_WAIT_MS);
		}
		state = QUIZ_CLOSED;
		state_until_ms = now_ms + RESULT_WAIT_MS;
		break;
	}
	case QUIZ_CLOSED:
	case QUIZ_BANNER:
		if (now_ms >= state_until_ms) {
			quiz_hide();
		}
		break;
	default:
		quiz_hide();
		break;
	}
}

/* hacktor/quiz/question: "<qid> <n_options> <time_limit_ms>" */
static void on_question(const char *topic, const char *payload)
{
	int qid;
	int options;
	int limit_ms;

	ARG_UNUSED(topic);

	/*
	 * TODO 11.1 (done): "7 4 20000". sscanf() returns how many numbers it
	 * read, like a regex match that has to fill all three groups. Anything
	 * else from the network is refused, not guessed at.
	 */
	if (sscanf(payload, "%d %d %d", &qid, &options, &limit_ms) != 3) {
		printk("quiz: bad question '%s'\n", payload);
		return;
	}
	if (options < 2 || options > MAX_OPTIONS || limit_ms < 1000 || limit_ms > 120000) {
		printk("quiz: question out of range: %d options, %d ms\n", options, limit_ms);
		return;
	}
	show_question(qid, options, limit_ms);
}

/* hacktor/quiz/result/<id>: "<qid> <correct> <points> <rank>" */
static void on_result(const char *topic, const char *payload)
{
	char text[32];
	int qid;
	int correct;
	int points;
	int rank;

	ARG_UNUSED(topic);

	if (sscanf(payload, "%d %d %d %d", &qid, &correct, &points, &rank) != 4) {
		printk("quiz: bad result '%s'\n", payload);
		return;
	}
	if (state == QUIZ_IDLE || qid != question_id) {
		return;
	}

	snprintk(text, sizeof(text), "%s\n+%d\n#%d", correct ? "Correct" : "Wrong", points, rank);
	show_banner(correct ? COLOR_CORRECT : COLOR_WRONG, text, RESULT_SHOW_MS);

	/* Short buzz for a right answer, long for a wrong one. */
	(void)haptic_play(correct ? HAPTIC_DOUBLE_CLICK : HAPTIC_ALERT_750MS);
}

/* hacktor/quiz/end: "<winner_id>" */
static void on_end(const char *topic, const char *payload)
{
	static const uint8_t fanfare[] = {
		HAPTIC_TRIPLE_CLICK, HAPTIC_PAUSE(200), HAPTIC_TRIPLE_CLICK,
		HAPTIC_PAUSE(200),   HAPTIC_ALERT_750MS,
	};
	char text[40];

	ARG_UNUSED(topic);

	if (strcmp(payload, net_watch_id()) == 0) {
		show_banner(COLOR_CORRECT, "YOU WIN!", END_SHOW_MS);
		(void)haptic_play_sequence(fanfare, ARRAY_SIZE(fanfare));
		return;
	}

	snprintk(text, sizeof(text), "Winner\n%.12s", payload);
	show_banner(COLOR_NEUTRAL, text, END_SHOW_MS);
}

static lv_obj_t *create_quadrant(lv_obj_t *parent, int index)
{
	static const char *const letters[MAX_OPTIONS] = {"A", "B", "C", "D"};
	const bool right = (index % 2) == 1;
	const bool bottom = index >= 2;
	lv_obj_t *quadrant = lv_obj_create(parent);
	lv_obj_t *letter;

	lv_obj_remove_style_all(quadrant);
	lv_obj_set_size(quadrant, QUADRANT_SIZE, QUADRANT_SIZE);
	lv_obj_set_pos(quadrant, right ? SCREEN_CENTER + QUADRANT_GAP / 2 : 0,
		       bottom ? SCREEN_CENTER + QUADRANT_GAP / 2 : 0);
	lv_obj_set_style_bg_color(quadrant, lv_color_hex(option_colors[index]), 0);
	lv_obj_set_style_bg_opa(quadrant, LV_OPA_COVER, 0);
	/* Let the tap fall through to the panel, which handles all four. */
	lv_obj_remove_flag(quadrant, LV_OBJ_FLAG_CLICKABLE);

	/* The screen is round: nudge the letter towards the visible part. */
	letter = lv_label_create(quadrant);
	lv_obj_set_style_text_font(letter, &lv_font_montserrat_32, 0);
	lv_obj_set_style_text_color(letter, lv_color_white(), 0);
	lv_label_set_text(letter, letters[index]);
	lv_obj_align(letter, LV_ALIGN_CENTER, right ? -10 : 10, bottom ? -10 : 10);

	return quadrant;
}

void quiz_init(void)
{
	panel = lv_obj_create(lv_layer_top());
	lv_obj_remove_style_all(panel);
	lv_obj_set_size(panel, SCREEN_SIZE, SCREEN_SIZE);
	lv_obj_set_style_bg_color(panel, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
	lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
	/* PRESSED fires when the finger lands; CLICKED would wait for the release. */
	lv_obj_add_event_cb(panel, panel_pressed_cb, LV_EVENT_PRESSED, NULL);

	for (int i = 0; i < MAX_OPTIONS; i++) {
		quadrants[i] = create_quadrant(panel, i);
	}

	/* Countdown: a white ring around the edge that empties as time runs out. */
	ring = lv_arc_create(panel);
	lv_obj_set_size(ring, SCREEN_SIZE, SCREEN_SIZE);
	lv_obj_center(ring);
	lv_arc_set_rotation(ring, 270);
	lv_arc_set_bg_angles(ring, 0, 360);
	lv_arc_set_range(ring, 0, 100);
	lv_obj_remove_style(ring, NULL, LV_PART_KNOB);
	lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_arc_width(ring, 6, LV_PART_MAIN);
	lv_obj_set_style_arc_width(ring, 6, LV_PART_INDICATOR);
	lv_obj_set_style_arc_opa(ring, LV_OPA_TRANSP, LV_PART_MAIN);
	lv_obj_set_style_arc_color(ring, lv_color_white(), LV_PART_INDICATOR);

	banner = lv_label_create(panel);
	lv_obj_set_style_text_font(banner, &lv_font_montserrat_32, 0);
	lv_obj_set_style_text_color(banner, lv_color_white(), 0);
	lv_obj_set_style_text_align(banner, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_center(banner);

	tick_timer = lv_timer_create(tick_timer_cb, TICK_MS, NULL);
	quiz_hide();

	snprintk(answer_topic, sizeof(answer_topic), "hacktor/quiz/answer/%s", net_watch_id());
	snprintk(result_topic, sizeof(result_topic), "hacktor/quiz/result/%s", net_watch_id());
	(void)net_subscribe("hacktor/quiz/question", on_question);
	(void)net_subscribe(result_topic, on_result);
	(void)net_subscribe("hacktor/quiz/end", on_end);
}

/* Shell: "quiz 4 10" shows a 4-option question for 10 s, without a broker. */
static int cmd_quiz(const struct shell *sh, size_t argc, char **argv)
{
	const int options = (argc > 1) ? atoi(argv[1]) : MAX_OPTIONS;
	const int seconds = (argc > 2) ? atoi(argv[2]) : 10;

	if (options < 2 || options > MAX_OPTIONS || seconds < 1 || seconds > 120) {
		shell_error(sh, "usage: quiz [options 2..4] [seconds 1..120]");
		return -EINVAL;
	}

	/* The shell has its own thread, so it must take the LVGL lock. */
	lvgl_lock();
	show_question(0, options, seconds * 1000);
	lvgl_unlock();

	return 0;
}
SHELL_CMD_ARG_REGISTER(quiz, NULL, "Show a test question: quiz [options] [seconds]", cmd_quiz, 1, 2);
