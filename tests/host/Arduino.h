#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>

class String {};

unsigned long millis();
void delay(unsigned long ms);
time_t testTime(time_t* out);
bool testLocalTime(const time_t* value, tm* out);

// Use a controlled UTC clock when compiling the actual reminder scheduler.
#define time testTime
#define localtime_r testLocalTime

using std::max;

template <typename T>
T constrain(T value, T minimum, T maximum) {
  return std::clamp(value, minimum, maximum);
}
