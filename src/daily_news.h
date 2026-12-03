#pragma once

#include "ui_language.h"
#include <cstdint>
#include <ctime>
#include <string_view>

struct NewsEdition {
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  UiLanguage language = UiLanguage::English;

  bool operator==(const NewsEdition& other) const {
    return year == other.year && month == other.month && day == other.day &&
           language == other.language;
  }
};

struct DailyNews {
  NewsEdition edition;
  time_t publishedAt = 0;
  unsigned priority = 0;
  char person[48] = "";
  char headline[192] = "";
  char summary[392] = "";
  char url[240] = "";
};

NewsEdition newsEdition(const std::tm& local, UiLanguage language);
void considerNewsItem(std::string_view item, time_t now, DailyNews& best);
bool fetchDailyNews(DailyNews& out);
