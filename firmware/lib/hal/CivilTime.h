// =====================================================================
//  CivilTime -- UTC calendar <-> unix seconds, no libc time zones.
//  Pure C++ (host-tested). days_from_civil / civil_from_days are Howard
//  Hinnant's public-domain algorithms: exact for the proleptic Gregorian
//  calendar, leap years included.
// =====================================================================
#pragma once
#include <stdint.h>

struct Civil {
  int year;  int month; int day;      // 1-based month and day
  int hour;  int minute; int second;
};

inline int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

inline int64_t toUnix(const Civil &c) {
  return daysFromCivil(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.minute * 60 + c.second;
}

inline Civil fromUnix(int64_t t) {
  int64_t z = t >= 0 ? t / 86400 : (t - 86399) / 86400;
  int64_t secs = t - z * 86400;
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  Civil c;
  c.day = (int)(doy - (153 * mp + 2) / 5 + 1);
  c.month = (int)(mp < 10 ? mp + 3 : mp - 9);
  c.year = (int)(yoe + era * 400 + (c.month <= 2));
  c.hour = (int)(secs / 3600); c.minute = (int)(secs / 60 % 60); c.second = (int)(secs % 60);
  return c;
}

// 0 = Sunday. 1970-01-01 (day 0) was a Thursday.
inline int weekdayOf(int64_t days) { return (int)(((days + 4) % 7 + 7) % 7); }

// US daylight saving (rules since 2007): from 2:00 standard time on the second Sunday
// of March until 2:00 daylight time (= 1:00 standard) on the first Sunday of November.
// std_offset_min is the zone's STANDARD offset (Pacific: -480).
inline bool usDstActive(int64_t utc, int std_offset_min) {
  int64_t std_t = utc + (int64_t)std_offset_min * 60;
  int y = fromUnix(std_t).year;
  int64_t mar8 = daysFromCivil(y, 3, 8), nov1 = daysFromCivil(y, 11, 1);
  int64_t start = (mar8 + (7 - weekdayOf(mar8)) % 7) * 86400 + 2 * 3600;
  int64_t end = (nov1 + (7 - weekdayOf(nov1)) % 7) * 86400 + 1 * 3600;
  return std_t >= start && std_t < end;
}

// local wall-clock seconds: UTC + the standard offset, + 1 h while US DST is on
inline int64_t localUnix(int64_t utc, int std_offset_min, bool us_dst) {
  int64_t t = utc + (int64_t)std_offset_min * 60;
  return us_dst && usDstActive(utc, std_offset_min) ? t + 3600 : t;
}
