#ifndef CLOCKUI_WALL_CLOCK_H
#define CLOCKUI_WALL_CLOCK_H

#include <chrono>
#include <ctime>

/* The system clock in a time zone, which is an offset from UTC. It starts out as UTC. */
inline int wall_clock_utc_offset_minutes;

inline std::tm wall_clock_get(int *millisecond = nullptr)
{
	using namespace std::chrono;

	const auto now = system_clock::now() + minutes(wall_clock_utc_offset_minutes);
	const std::time_t seconds = system_clock::to_time_t(now);
	std::tm t;

	gmtime_r(&seconds, &t);
	if (millisecond) {
		*millisecond = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
	}
	return t;
}

inline double wall_clock_seconds_of_day()
{
	int ms;
	const std::tm t = wall_clock_get(&ms);

	return t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec + ms / 1000.0;
}

#endif /* CLOCKUI_WALL_CLOCK_H */
