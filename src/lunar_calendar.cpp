#include "lunar_calendar.h"
#include <cstdint>

namespace {

struct LunarYear {
  uint16_t longMonths;  // Bit 0 is the first month; set bits are 30 days.
  uint8_t newYearDay;   // Days after January 1.
  uint8_t leapMonth;    // A duplicate month number, or zero.
};

constexpr int firstLunarYear = 1999, lastLunarYear = 2099;
// New moons and major solar terms from JPL DE440s, calculated with Skyfield
// at UTC+7. Month 11 contains the winter solstice. In a 13-month cycle the
// first following month without a major solar term repeats its predecessor.
// https://ssd.jpl.nasa.gov/doc/de440_de441.html
// https://honguyenviet.com/amlich/calrules.html
constexpr LunarYear lunarYears[] = {
    {0x0749, 46,  0},  // 1999-02-16
    {0x0693, 35,  0},  // 2000-02-05
    {0x152b, 23,  4},  // 2001-01-24
    {0x052b, 42,  0},  // 2002-02-12
    {0x0a5b, 31,  0},  // 2003-02-01
    {0x155a, 21,  2},  // 2004-01-22
    {0x056a, 39,  0},  // 2005-02-09
    {0x0b65, 28,  7},  // 2006-01-29
    {0x0ba5, 47,  0},  // 2007-02-17
    {0x0d49, 37,  0},  // 2008-02-07
    {0x1a95, 25,  5},  // 2009-01-26
    {0x0a95, 44,  0},  // 2010-02-14
    {0x052d, 33,  0},  // 2011-02-03
    {0x0aad, 22,  4},  // 2012-01-23
    {0x0ab5, 40,  0},  // 2013-02-10
    {0x15aa, 30,  9},  // 2014-01-31
    {0x05d2, 49,  0},  // 2015-02-19
    {0x0da5, 38,  0},  // 2016-02-08
    {0x1d4a, 27,  6},  // 2017-01-28
    {0x0e4a, 46,  0},  // 2018-02-16
    {0x0c96, 35,  0},  // 2019-02-05
    {0x192e, 24,  4},  // 2020-01-25
    {0x0556, 42,  0},  // 2021-02-12
    {0x0ab5, 31,  0},  // 2022-02-01
    {0x15b2, 21,  2},  // 2023-01-22
    {0x06d2, 40,  0},  // 2024-02-10
    {0x0ea5, 28,  6},  // 2025-01-29
    {0x0725, 47,  0},  // 2026-02-17
    {0x064b, 36,  0},  // 2027-02-06
    {0x0c97, 25,  5},  // 2028-01-26
    {0x04ab, 43,  0},  // 2029-02-13
    {0x055b, 32,  0},  // 2030-02-02
    {0x0ada, 22,  3},  // 2031-01-23
    {0x0b6a, 41,  0},  // 2032-02-11
    {0x1752, 30, 11},  // 2033-01-31
    {0x0b92, 49,  0},  // 2034-02-19
    {0x0b25, 38,  0},  // 2035-02-08
    {0x1a4b, 27,  6},  // 2036-01-28
    {0x0a4d, 45,  0},  // 2037-02-15
    {0x04ad, 34,  0},  // 2038-02-04
    {0x095b, 23,  5},  // 2039-01-24
    {0x05ad, 42,  0},  // 2040-02-12
    {0x0baa, 31,  0},  // 2041-02-01
    {0x1b52, 21,  2},  // 2042-01-22
    {0x0d92, 40,  0},  // 2043-02-10
    {0x1d25, 29,  7},  // 2044-01-30
    {0x0d25, 47,  0},  // 2045-02-17
    {0x0a55, 36,  0},  // 2046-02-06
    {0x14ad, 25,  5},  // 2047-01-26
    {0x04b6, 44,  0},  // 2048-02-14
    {0x06b5, 32,  0},  // 2049-02-02
    {0x0daa, 22,  3},  // 2050-01-23
    {0x0eca, 41,  0},  // 2051-02-11
    {0x0e92, 31,  8},  // 2052-02-01
    {0x0e93, 48,  0},  // 2053-02-18
    {0x0d26, 38,  0},  // 2054-02-08
    {0x0a56, 27,  6},  // 2055-01-28
    {0x0a5b, 45,  0},  // 2056-02-15
    {0x055a, 34,  0},  // 2057-02-04
    {0x0ad5, 23,  4},  // 2058-01-24
    {0x0b55, 42,  0},  // 2059-02-12
    {0x074a, 32,  0},  // 2060-02-02
    {0x0e93, 20,  3},  // 2061-01-21
    {0x0a93, 39,  0},  // 2062-02-09
    {0x152b, 28,  7},  // 2063-01-29
    {0x052b, 47,  0},  // 2064-02-17
    {0x0a9b, 35,  0},  // 2065-02-05
    {0x155a, 25,  5},  // 2066-01-26
    {0x056a, 44,  0},  // 2067-02-14
    {0x0b65, 33,  0},  // 2068-02-03
    {0x174a, 22,  4},  // 2069-01-23
    {0x0d4a, 41,  0},  // 2070-02-11
    {0x1a95, 30,  8},  // 2071-01-31
    {0x0c95, 49,  0},  // 2072-02-19
    {0x092d, 37,  0},  // 2073-02-07
    {0x0aad, 26,  6},  // 2074-01-27
    {0x0ab5, 45,  0},  // 2075-02-15
    {0x05aa, 35,  0},  // 2076-02-05
    {0x0ba5, 23,  4},  // 2077-01-24
    {0x0ea5, 42,  0},  // 2078-02-12
    {0x0d4a, 32,  0},  // 2079-02-02
    {0x1d15, 21,  3},  // 2080-01-22
    {0x0c96, 39,  0},  // 2081-02-09
    {0x1956, 28,  7},  // 2082-01-29
    {0x0556, 47,  0},  // 2083-02-17
    {0x0ab5, 36,  0},  // 2084-02-06
    {0x15b4, 25,  5},  // 2085-01-26
    {0x06d4, 44,  0},  // 2086-02-14
    {0x0ea5, 33,  0},  // 2087-02-03
    {0x0e8a, 23,  4},  // 2088-01-24
    {0x068b, 40,  0},  // 2089-02-10
    {0x1497, 29,  8},  // 2090-01-30
    {0x04ab, 48,  0},  // 2091-02-18
    {0x095b, 37,  0},  // 2092-02-07
    {0x0ada, 26,  6},  // 2093-01-27
    {0x0b6a, 45,  0},  // 2094-02-15
    {0x0754, 35,  0},  // 2095-02-05
    {0x1725, 24,  4},  // 2096-01-25
    {0x0b45, 42,  0},  // 2097-02-12
    {0x0a8b, 31,  0},  // 2098-02-01
    {0x152b, 20,  2},  // 2099-01-21
};
static_assert(sizeof(lunarYears) / sizeof(lunarYears[0]) == lastLunarYear - firstLunarYear + 1);

bool gregorianLeap(int year) {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

}  // namespace

LunarDate vietnameseLunarDate(const std::tm& local) {
  const int year = local.tm_year + 1900;
  if (year <= firstLunarYear || year > lastLunarYear ||
      local.tm_yday < 0 || local.tm_yday >= 365 + gregorianLeap(year)) return {};
  const auto* calendar = &lunarYears[year - firstLunarYear];
  int day = local.tm_yday;
  if (day < calendar->newYearDay) {
    day += 365 + gregorianLeap(year - 1);
    --calendar;
  }
  day -= calendar->newYearDay;
  const unsigned monthCount = calendar->leapMonth ? 13 : 12;
  for (unsigned index = 0; index < monthCount; ++index) {
    const int length = 29 + ((calendar->longMonths >> index) & 1);
    if (day < length) {
      const bool afterLeap = calendar->leapMonth && index >= calendar->leapMonth;
      return {static_cast<unsigned>(day + 1), index + 1 - afterLeap,
              afterLeap && index == calendar->leapMonth};
    }
    day -= length;
  }
  return {};
}
