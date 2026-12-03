#include "daily_news.h"
#include "background_tls.h"
#include "version.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace {

class NewsFeedReader final : public Stream {
 public:
  NewsFeedReader(time_t now, DailyNews& news, const NewsReadHistory& history)
      : now(now), news(news), history(history) {
    item.reserve(maxItemBytes);
  }

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

  size_t write(uint8_t byte) override { return write(&byte, 1); }

  size_t write(const uint8_t* bytes, size_t count) override {
    if (count > maxFeedBytes - received) return 0;
    received += count;
    for (size_t i = 0; i < count; ++i) {
      const char byte = static_cast<char>(bytes[i]);
      const char* marker = inItem ? "</item>" : "<item>";
      if (inItem && validItem)
        validItem = item.length() < maxItemBytes && item.concat(byte);
      matched = byte == marker[matched] ? matched + 1 : byte == marker[0] ? 1 : 0;
      if (marker[matched]) continue;
      matched = 0;
      if (inItem && validItem && item.length() >= strlen(marker))
        considerNewsItem({item.c_str(), item.length() - strlen(marker)}, now, news, history);
      item.remove(0);
      inItem = !inItem;
      validItem = true;
    }
    return count;
  }

 private:
  static constexpr size_t maxFeedBytes = 128 * 1024, maxItemBytes = 4096;
  time_t now;
  DailyNews& news;
  const NewsReadHistory& history;
  String item;
  size_t received = 0, matched = 0;
  bool inItem = false, validItem = true;
};

bool readFeed(const char* url, time_t now, DailyNews& out, const NewsReadHistory& history) try {
  const std::lock_guard<std::mutex> lock(backgroundTlsMutex);
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(4);
  HTTPClient http;
  // VnExpress requires HTTP/1.1 and can send RSS with chunked transfer encoding.
  http.setReuse(false);
  http.setAcceptEncoding("identity");
  http.setConnectTimeout(3500);
  http.setTimeout(3500);
  if (!http.begin(client, url)) return false;
  http.setUserAgent("DeskBuddy/" DESKBUDDY_VERSION " (https://github.com/btanh258/DeskBuddy)");
  if (http.GET() != HTTP_CODE_OK) return false;
  NewsFeedReader reader(now, out, history);
  return http.writeToStream(&reader) > 0;
} catch (const std::bad_alloc&) {
  return false;
}

}  // namespace

bool fetchDailyNews(DailyNews& out, const NewsReadHistory& history) {
  constexpr const char* feedsVi[] = {"https://vnexpress.net/rss/the-gioi.rss",
                                     "https://vnexpress.net/rss/kinh-doanh.rss",
                                     "https://vnexpress.net/rss/khoa-hoc-cong-nghe.rss"};
  constexpr const char* feedsEn[] = {"https://e.vnexpress.net/rss/world.rss",
                                     "https://e.vnexpress.net/rss/business.rss",
                                     "https://e.vnexpress.net/rss/tech.rss"};
  const auto& feeds = out.edition.language == UiLanguage::Vietnamese ? feedsVi : feedsEn;
  bool received = false;
  for (const char* url : feeds) {
    if (readFeed(url, time(nullptr), out, history)) received = true;
  }
  return received;
}
