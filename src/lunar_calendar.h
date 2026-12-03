#pragma once

#include <ctime>

struct LunarDate {
  unsigned day = 0, month = 0;
  bool leap = false;
};

LunarDate vietnameseLunarDate(const std::tm& local);
