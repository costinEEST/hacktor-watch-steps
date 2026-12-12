/*
 * Clock: local wall time, kept as "a known moment + time since then".
 *
 * The watch has no battery-backed real-time clock. It starts from the moment
 * the firmware was compiled and, once the network is up, takes the real time
 * from the hacktor/time MQTT topic.
 */

#ifndef HACKTOR_CLOCK_H_
#define HACKTOR_CLOCK_H_

#include <stdbool.h>
#include <stdint.h>

struct clock_time {
	int year;
	int month;  /* 1..12 */
	int day;    /* 1..31 */
	int wday;   /* 0 = Sunday */
	int hour;
	int minute;
	int second;
};

/* Start counting from the time this file was compiled. */
void clock_init(void);

/* Set the time from a Unix timestamp (UTC seconds) and the local UTC offset. */
void clock_set(int64_t unix_s, int utc_offset_min);

/* True once clock_set() has been called. */
bool clock_is_synced(void);

/* Current local date and time. */
void clock_get(struct clock_time *t);

/* Milliseconds since local midnight, 0..86399999. Drives the watch hands. */
uint32_t clock_ms_of_day(void);

#endif /* HACKTOR_CLOCK_H_ */
