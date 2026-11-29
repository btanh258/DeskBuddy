#ifdef DESKBUDDY_WOKWI
#include "sim_clock.h"
#include "data.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <sys/time.h>

namespace {

bool leap(int year) {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

}  // namespace

void seedSimulatorClock(const char* date) {
  if (clockReady() || !date || !*date) return;
  int day, year, hour, minute, second, end = 0;
  char name[4] = {};
  if (sscanf(date, "%*3s, %2d %3s %4d %2d:%2d:%2d GMT%n",
             &day, name, &year, &hour, &minute, &second, &end) != 6 ||
      !end || date[end] != '\0' || year < 2023 || year > 2099 ||
      day < 1 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) return;
  static constexpr const char* months[] =
      {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  static constexpr int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int month = 0;
  while (month < 12 && strcmp(months[month], name) != 0) ++month;
  if (month == 12 || day > lengths[month] + (month == 1 && leap(year))) return;
  time_t days = day - 1;
  for (int y = 1970; y < year; ++y) days += 365 + leap(y);
  for (int m = 0; m < month; ++m) days += lengths[m] + (m == 1 && leap(year));
  const timeval timestamp{days * 86400 + hour * 3600 + minute * 60 + second, 0};
  if (timestamp.tv_sec < ClockValidSince) return;

  // Weather and Moonraker can obtain a date at the same time.
  static std::atomic_flag seeding = ATOMIC_FLAG_INIT;
  if (seeding.test_and_set()) return;
  const bool seeded = !clockReady() && settimeofday(&timestamp, nullptr) == 0;
  seeding.clear();
  if (seeded) Serial.println("Wokwi clock initialized from HTTP Date");
}
#endif
