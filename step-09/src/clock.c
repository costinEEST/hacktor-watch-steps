#include "clock.h"

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/spinlock.h>

#define MS_PER_DAY 86400000LL

/* Local time in ms since 1970-01-01, at the moment base_uptime_ms was taken. */
static int64_t base_local_ms;
static int64_t base_uptime_ms;
static bool synced;
static struct k_spinlock lock;

/* Days since 1970-01-01 for a calendar date. */
static int64_t days_from_date(int year, int month, int day)
{
	year -= month <= 2;

	const int64_t era = (year >= 0 ? year : year - 399) / 400;
	const int64_t yoe = year - era * 400;
	const int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
	const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;

	return era * 146097 + doe - 719468;
}

/* The reverse: calendar date for a number of days since 1970-01-01. */
static void date_from_days(int64_t days, int *year, int *month, int *day)
{
	days += 719468;

	const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
	const int64_t doe = days - era * 146097;
	const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const int64_t mp = (5 * doy + 2) / 153;

	*day = (int)(doy - (153 * mp + 2) / 5 + 1);
	*month = (int)(mp < 10 ? mp + 3 : mp - 9);
	*year = (int)(yoe + era * 400 + (*month <= 2));
}

static int64_t now_local_ms(void)
{
	k_spinlock_key_t key = k_spin_lock(&lock);
	const int64_t now = base_local_ms + (k_uptime_get() - base_uptime_ms);

	k_spin_unlock(&lock, key);
	return now;
}

static void set_local_ms(int64_t local_ms, bool from_network)
{
	k_spinlock_key_t key = k_spin_lock(&lock);

	base_local_ms = local_ms;
	base_uptime_ms = k_uptime_get();
	synced = from_network;
	k_spin_unlock(&lock, key);
}

void clock_init(void)
{
	/* The compiler fills these in: "Dec  9 2026" and "13:17:42". */
	static const char build_date[] = __DATE__;
	static const char build_time[] = __TIME__;
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	int month = 1;

	for (int i = 0; i < 12; i++) {
		if (strncmp(build_date, &months[i * 3], 3) == 0) {
			month = i + 1;
			break;
		}
	}

	const int day = (build_date[4] == ' ' ? 0 : build_date[4] - '0') * 10 +
			(build_date[5] - '0');
	const int year = (build_date[7] - '0') * 1000 + (build_date[8] - '0') * 100 +
			 (build_date[9] - '0') * 10 + (build_date[10] - '0');
	const int hour = (build_time[0] - '0') * 10 + (build_time[1] - '0');
	const int minute = (build_time[3] - '0') * 10 + (build_time[4] - '0');
	const int second = (build_time[6] - '0') * 10 + (build_time[7] - '0');

	set_local_ms(days_from_date(year, month, day) * MS_PER_DAY +
		     (hour * 3600LL + minute * 60LL + second) * 1000LL, false);
}

void clock_set(int64_t unix_s, int utc_offset_min)
{
	set_local_ms((unix_s + utc_offset_min * 60LL) * 1000LL, true);
}

bool clock_is_synced(void)
{
	return synced;
}

void clock_get(struct clock_time *t)
{
	const int64_t now_s = now_local_ms() / 1000;
	const int64_t days = now_s / 86400;
	const int second_of_day = (int)(now_s % 86400);

	date_from_days(days, &t->year, &t->month, &t->day);
	t->wday = (int)((days + 4) % 7); /* 1970-01-01 was a Thursday */
	t->hour = second_of_day / 3600;
	t->minute = (second_of_day / 60) % 60;
	t->second = second_of_day % 60;
}

uint32_t clock_ms_of_day(void)
{
	return (uint32_t)(now_local_ms() % MS_PER_DAY);
}
