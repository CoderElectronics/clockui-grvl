#ifndef ALARM_CLOCK_WALL_CLOCK_H
#define ALARM_CLOCK_WALL_CLOCK_H

#include <cstdint>

struct wall_time {
	int year;
	int month; /* 1..12 */
	int mday; /* 1..31 */
	int wday; /* 0 = Monday .. 6 = Sunday */
	int hour;
	int minute;
	int second;
	int millisecond;
};

/*
 * There is no battery backed RTC on the target boards, so the clock starts at the
 * time the firmware was built and runs on the kernel uptime. A real device would
 * set the offset from NTP over Wi-Fi.
 */
void wall_clock_get(struct wall_time *t);

/*
 * The offset of the time zone from UTC, in minutes. The firmware treats its build time as UTC, which
 * a real device would get from NTP.
 */
void wall_clock_set_utc_offset(int minutes);

/* Seconds since midnight in the time zone, with the fractional part */
double wall_clock_seconds_of_day();

#endif /* ALARM_CLOCK_WALL_CLOCK_H */
