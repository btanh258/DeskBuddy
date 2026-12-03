#pragma once

#include "ui_language.h"
#include <cstdint>
#include <ctime>
#include <string_view>

struct NewsEdition {
  uint16_t year = 0;
  uint8_t month = 0, day = 0;
  UiLanguage language = UiLanguage::English;

  uint32_t dateKey() const { return year * 10000U + month * 100U + day; }

  bool operator==(const NewsEdition& other) const {
    return year == other.year && month == other.month && day == other.day &&
           language == other.language;
  }
};

struct NewsReadHistory {
  static constexpr unsigned dailyLimit = 10;
  uint32_t date = 0;
  uint32_t next = 0;
  uint32_t articles[64] = {};

  bool contains(const NewsEdition& edition, uint32_t article) const;
  bool limitReached(const NewsEdition& edition) const;
  void mark(const NewsEdition& edition, uint32_t article);
};

struct DailyNews {
  NewsEdition edition;
  time_t publishedAt = 0;
  unsigned priority = 0;
  uint32_t article = 0;
  char person[48] = "";
  char headline[192] = "";
  char summary[392] = "";
  char url[240] = "";
};

struct DailyNewsList {
  NewsEdition edition;
  unsigned count = 0;
  DailyNews articles[NewsReadHistory::dailyLimit];

  const DailyNews* nextUnread(const NewsReadHistory& history, uint32_t current = 0) const;
};

NewsEdition newsEdition(const std::tm& local, UiLanguage language);
void considerNewsItem(std::string_view item, time_t now, DailyNewsList& list,
                      const NewsReadHistory& history, bool featured);
bool fetchDailyNews(DailyNewsList& out, const NewsReadHistory& history);
