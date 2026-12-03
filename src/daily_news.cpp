#include "daily_news.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

NewsEdition newsEdition(const std::tm& local, UiLanguage language) {
  return {static_cast<uint16_t>(local.tm_year + 1900),
          static_cast<uint8_t>(local.tm_mon + 1), static_cast<uint8_t>(local.tm_mday), language};
}

bool NewsReadHistory::contains(const NewsEdition& edition, uint32_t article) const {
  if (!article || date != edition.dateKey()) return false;
  for (const auto seen : articles)
    if (seen == article) return true;
  return false;
}

bool NewsReadHistory::limitReached(const NewsEdition& edition) const {
  return date == edition.dateKey() && articles[dailyLimit - 1] != 0;
}

void NewsReadHistory::mark(const NewsEdition& edition, uint32_t article) {
  if (!edition.year || !article || contains(edition, article)) return;
  if (date != edition.dateKey()) {
    *this = {};
    date = edition.dateKey();
  }
  constexpr size_t capacity = sizeof(articles) / sizeof(articles[0]);
  articles[next % capacity] = article;
  next = (next + 1) % capacity;
}

namespace {

uint32_t articleId(std::string_view url) {
  uint32_t hash = 2166136261U;
  for (const auto c : url) {
    if (c == '?' || c == '#') break;
    hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
  }
  return hash ? hash : 1U;
}

std::string_view element(std::string_view xml, const char* open, const char* close) {
  const auto start = xml.find(open);
  if (start == std::string_view::npos) return {};
  const auto content = start + strlen(open);
  const auto end = xml.find(close, content);
  if (end == std::string_view::npos) return {};
  auto value = xml.substr(content, end - content);
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  value = value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
  if (value.substr(0, 9) == "<![CDATA[" && value.size() >= 12 && value.substr(value.size() - 3) == "]]>")
    value = value.substr(9, value.size() - 12);
  return value;
}

unsigned decodeEntity(std::string_view entity) {
  if (entity == "amp") return '&';
  if (entity == "quot") return '"';
  if (entity == "apos") return '\'';
  if (entity == "lt") return '<';
  if (entity == "gt") return '>';
  if (entity == "nbsp") return ' ';
  if (entity == "ndash") return 0x2013;
  if (entity == "mdash") return 0x2014;
  if (entity.size() < 2 || entity.front() != '#') return 0;
  const bool hex = entity[1] == 'x' || entity[1] == 'X';
  const auto digits = entity.substr(hex ? 2 : 1);
  if (digits.empty() || digits.size() > 6) return 0;
  char number[7] = {};
  memcpy(number, digits.data(), digits.size());
  char* end = nullptr;
  const auto code = strtoul(number, &end, hex ? 16 : 10);
  return end == number + digits.size() && code >= 32 && code <= 0x10ffff &&
         (code < 0xd800 || code > 0xdfff) ? static_cast<unsigned>(code) : 0;
}

size_t utf8(unsigned code, char* out) {
  if (code < 0x80) {
    out[0] = static_cast<char>(code);
    return 1;
  }
  const size_t count = code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
  for (size_t i = count - 1; i > 0; --i) {
    out[i] = static_cast<char>(0x80 | (code & 0x3f));
    code >>= 6;
  }
  out[0] = static_cast<char>((count == 2 ? 0xc0 : count == 3 ? 0xe0 : 0xf0) | code);
  return count;
}

template<size_t N>
void plainText(std::string_view text, char (&out)[N]) {
  size_t used = 0;
  bool space = false;
  for (size_t i = 0; i < text.size();) {
    char generated[4];
    const char* bytes = text.data() + i;
    size_t length = 1, consumed = 1;
    const auto first = static_cast<unsigned char>(text[i]);
    if (first == '<') {
      const auto end = text.find('>', i + 1);
      if (end == std::string_view::npos) break;
      if (text.substr(i, 3) == "<br" || text.substr(i, 3) == "</p") space = used != 0;
      i = end + 1;
      continue;
    }
    if (first == '&') {
      const auto end = text.find(';', i + 1);
      if (end != std::string_view::npos && end - i <= 10) {
        const unsigned code = decodeEntity(text.substr(i + 1, end - i - 1));
        if (code) {
          length = utf8(code == 0xa0 ? ' ' : code, generated);
          bytes = generated;
          consumed = end - i + 1;
        }
      }
    } else if (first >= 0x80) {
      length = consumed = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
      if (i + length > text.size()) break;
    }
    i += consumed;
    if (length == 1 && std::isspace(static_cast<unsigned char>(*bytes))) {
      space = used != 0;
      continue;
    }
    if (used + space + length >= N) {
      if (used + 3 < N) { memcpy(out + used, "…", 3); used += 3; }
      break;
    }
    if (space) out[used++] = ' ';
    space = false;
    memcpy(out + used, bytes, length);
    used += length;
  }
  out[used] = '\0';
}

int leapYears(int year) { return year / 4 - year / 100 + year / 400; }

time_t rssPublicationTime(std::string_view value) {
  char stamp[48];
  plainText(value, stamp);
  const char* start = strchr(stamp, ',');
  int day, year, hour, minute, second;
  char month[4], zone[8];
  if (sscanf(start ? start + 1 : stamp, "%d %3s %d %d:%d:%d %7s",
             &day, month, &year, &hour, &minute, &second, zone) != 7) return 0;
  if (year < 2000 || year > 2199 || day < 1 || hour < 0 || hour > 23 ||
      minute < 0 || minute > 59 || second < 0 || second > 59) return 0;
  constexpr char months[][4] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  constexpr int untilMonth[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
  unsigned index = 0;
  while (index < 12 && strcmp(month, months[index])) ++index;
  const bool leap = leapYears(year) != leapYears(year - 1);
  if (index == 12 || day > untilMonth[index + 1] - untilMonth[index] + (index == 1 && leap)) return 0;
  int offsetMinutes = 0;
  if (zone[0] == '+' || zone[0] == '-') {
    if (strlen(zone) != 5) return 0;
    for (unsigned i = 1; i < 5; ++i)
      if (!std::isdigit(static_cast<unsigned char>(zone[i]))) return 0;
    const int hours = (zone[1] - '0') * 10 + zone[2] - '0';
    const int minutes = (zone[3] - '0') * 10 + zone[4] - '0';
    if (hours > 23 || minutes > 59) return 0;
    offsetMinutes = (zone[0] == '-' ? -1 : 1) * (60 * hours + minutes);
  } else if (strcmp(zone, "GMT") && strcmp(zone, "UTC")) return 0;
  const int days = (year - 1970) * 365 + leapYears(year - 1) - leapYears(1969) +
                   untilMonth[index] + day - 1 + (index > 1 && leap);
  return static_cast<time_t>(static_cast<int64_t>(days) * 86400 + hour * 3600 +
                            (minute - offsetMinutes) * 60 + second);
}

template<size_t N>
bool containsAny(const char* text, const char* const (&terms)[N]) {
  for (const char* term : terms)
    if (strstr(text, term)) return true;
  return false;
}

unsigned personNewsPriority(const char* headline, char (&person)[sizeof(DailyNews::person)]) {
  char lower[sizeof(DailyNews::headline)];
  size_t i = 0;
  for (; headline[i]; ++i) {
    const auto c = static_cast<unsigned char>(headline[i]);
    lower[i] = c < 128 ? static_cast<char>(std::tolower(c)) : headline[i];
  }
  lower[i] = '\0';
  constexpr const char* people[] = {"jensen huang", "warren buffett", "elon musk", "sam altman", "tim cook",
    "sundar pichai", "satya nadella", "mark zuckerberg", "jeff bezos", "bill gates", "donald trump",
    "xi jinping", "tập cận bình", "kim jong", "vladimir putin", "zelensky", "emmanuel macron", "narendra modi",
    "tô lâm", "phạm nhật vượng", "pham nhat vuong", "lionel messi", "cristiano ronaldo", "taylor swift"};
  constexpr const char* positions[] = {"ceo ", "chief executive", "tổng giám đốc", "tổng thống", "thủ tướng",
    "chủ tịch ", "president ", "prime minister", "founder ", "nhà sáng lập", "giáo hoàng", "pope ",
    "billionaire ", "tỷ phú ", "oscar-winning", "đoạt oscar", "world champion"};
  constexpr const char* speculative[] = {"tin đồn", "đồn đoán", "tin giả", "giả mạo", "nhìn lại", "di sản", "bài học",
    "bí quyết", "từng ", "rumor", "rumour", "hoax", "fake news", "looking back", "legacy", "lessons", "could die",
    "có thể qua đời", "phủ nhận", "denies"};
  if (containsAny(lower, speculative)) return 0;
  for (const char* name : people) {
    if (const char* found = strstr(lower, name)) {
      memcpy(person, headline + (found - lower), strlen(name));
      person[strlen(name)] = '\0';
      break;
    }
  }
  const bool named = *person;
  if (!named && !containsAny(lower, positions)) return 0;
  constexpr const char* milestones[] = {"qua đời", "từ trần", "từ chức", "sa thải", "miễn nhiệm", "nhậm chức",
    "bổ nhiệm", "tái bổ nhiệm", "tái đắc cử", "trở lại", "nghỉ hưu", "đắc cử",
    "dies", "has died", "passed away", "resigns", "steps down", "fired", "dismissed",
    "reinstated", "reappointed", "takes office", "appointed", "retires", "elected", "returns as"};
  if (containsAny(lower, milestones)) return named ? 4 : 3;
  constexpr const char* actions[] = {"điều trần", "tuyên bố", "ký thỏa thuận", "chuyến thăm", "gặp ",
    "phát biểu", "testif", "hearing", "announces", "signs ", "state visit", "meets ", "launches",
    "pours $", "commits $", "rót vốn"};
  return containsAny(lower, actions) ? (named ? 2 : 1) : 0;
}

}  // namespace

const DailyNews* DailyNewsList::nextUnread(const NewsReadHistory& history, uint32_t current) const {
  if (history.limitReached(edition)) return nullptr;
  for (unsigned i = 0; i < count; ++i) {
    const auto& article = articles[i];
    if (article.article != current && !history.contains(edition, article.article)) return &article;
  }
  return nullptr;
}

void considerNewsItem(std::string_view item, time_t now, DailyNewsList& list,
                      const NewsReadHistory& history, bool featured) {
  const auto published = rssPublicationTime(element(item, "<pubDate>", "</pubDate>"));
  std::tm local{};
  if (!published || published > now) return;
#ifdef _WIN32
  if (localtime_s(&local, &published) != 0) return;
#else
  if (!localtime_r(&published, &local)) return;
#endif
  if (!(newsEdition(local, list.edition.language) == list.edition)) return;
  DailyNews candidate{list.edition};
  plainText(element(item, "<title>", "</title>"), candidate.headline);
  if (!*candidate.headline) return;
  const auto priority = personNewsPriority(candidate.headline, candidate.person);
  if (!priority) candidate.person[0] = '\0';
  candidate.priority = priority ? priority + 2 : featured ? 2 : 1;
  candidate.publishedAt = published;
  const auto address = element(item, "<link>", "</link>");
  const std::string_view origin = list.edition.language == UiLanguage::Vietnamese ?
      "https://vnexpress.net/" : "https://e.vnexpress.net/";
  if (address.size() <= origin.size() || address.size() >= sizeof(candidate.url) ||
      address.substr(0, origin.size()) != origin) return;
  plainText(address, candidate.url);
  candidate.article = articleId(candidate.url);
  const bool alreadyRead = history.contains(list.edition, candidate.article);
  if (!alreadyRead && history.limitReached(list.edition)) return;

  unsigned rank = 0, duplicate = list.count;
  for (unsigned i = 0; i < list.count; ++i) {
    const auto& existing = list.articles[i];
    const bool existingRead = history.contains(list.edition, existing.article);
    const bool outranks = alreadyRead != existingRead ? !alreadyRead :
        candidate.priority > existing.priority ||
        (candidate.priority == existing.priority && published > existing.publishedAt);
    if (!outranks) ++rank;
    if (candidate.article == existing.article) {
      if (!outranks) return;
      duplicate = i;
    }
  }
  if (rank >= NewsReadHistory::dailyLimit) return;
  plainText(element(item, "<description>", "</description>"), candidate.summary);
  if (duplicate == list.count && list.count < NewsReadHistory::dailyLimit) ++list.count;
  const unsigned last = duplicate < list.count ? duplicate : list.count - 1;
  for (unsigned i = last; i > rank; --i) list.articles[i] = list.articles[i - 1];
  list.articles[rank] = candidate;
}
