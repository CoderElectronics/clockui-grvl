#include "wall_clock.h"

#include <cstring>

#include <zephyr/kernel.h>

namespace {

constexpr int64_t MS_PER_DAY = 24 * 60 * 60 * 1000LL;

/* Days since 1970-01-01 of a civil date, http://howardhinnant.github.io/date_algorithms.html */
constexpr int64_t days_from_civil(int64_t y, int m, int d)
{
	y -= m <= 2;
	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const int64_t yoe = y - era * 400;
	const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

void civil_from_days(int64_t z, int *year, int *month, int *day)
{
	z += 719468;
	const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
	const int64_t doe = z - era * 146097;
	const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const int64_t mp = (5 * doy + 2) / 153;
	*day = doy - (153 * mp + 2) / 5 + 1;
	*month = mp < 10 ? mp + 3 : mp - 9;
	*year = yoe + era * 400 + (*month <= 2);
}

/* __DATE__ is "Nov 16 2026" and __TIME__ is "13:07:42" */
int64_t build_time_ms()
{
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	const char *date = __DATE__;
	const char *time = __TIME__;

	int month = 1;
	for (int i = 0; i < 12; i++) {
		if (strncmp(date, months + i * 3, 3) == 0) {
			month = i + 1;
		}
	}
	const int day = (date[4] == ' ' ? 0 : date[4] - '0') * 10 + (date[5] - '0');
	const int year = (date[7] - '0') * 1000 + (date[8] - '0') * 100 + (date[9] - '0') * 10 + (date[10] - '0');
	const int hour = (time[0] - '0') * 10 + (time[1] - '0');
	const int minute = (time[3] - '0') * 10 + (time[4] - '0');
	const int second = (time[6] - '0') * 10 + (time[7] - '0');

	return days_from_civil(year, month, day) * MS_PER_DAY + ((hour * 60 + minute) * 60 + second) * 1000LL;
}

int utc_offset_minutes;

int64_t now_ms()
{
	static const int64_t start = build_time_ms();

	return start + k_uptime_get() + utc_offset_minutes * 60 * 1000LL;
}

} /* namespace */

void wall_clock_set_utc_offset(int minutes)
{
	utc_offset_minutes = minutes;
}

void wall_clock_get(struct wall_time *t)
{
	const int64_t ms = now_ms();
	const int64_t days = ms / MS_PER_DAY;
	const int64_t ms_of_day = ms % MS_PER_DAY;

	civil_from_days(days, &t->year, &t->month, &t->mday);
	/* 1970-01-01 was a Thursday */
	t->wday = (days + 3) % 7;
	t->hour = ms_of_day / 3600000;
	t->minute = (ms_of_day / 60000) % 60;
	t->second = (ms_of_day / 1000) % 60;
	t->millisecond = ms_of_day % 1000;
}

double wall_clock_seconds_of_day()
{
	return (now_ms() % MS_PER_DAY) / 1000.0;
}
