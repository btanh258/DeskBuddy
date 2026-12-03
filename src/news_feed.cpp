#include "daily_news.h"
#include "background_tls.h"
#include "version.h"

#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <http_parser.h>

namespace {

class NewsFeedReader {
 public:
  NewsFeedReader(time_t now, DailyNewsList& news, const NewsReadHistory& history, bool featured)
      : now(now), news(news), history(history), featured(featured) {
    item.reserve(1024);
  }

  size_t itemCount() const { return items; }
  size_t byteCount() const { return received; }
  bool isFeed() const { return items || rssClosed; }
  bool complete = false;

  bool consume(const char* bytes, size_t count) {
    if (count > maxFeedBytes - received) return false;
    received += count;
    for (size_t i = 0; i < count; ++i) {
      const char byte = static_cast<char>(bytes[i]);
      if (!inItem && !rssClosed) {
        constexpr char closeRss[] = "</rss>";
        rssMatched = byte == closeRss[rssMatched] ? rssMatched + 1 : byte == '<' ? 1 : 0;
        rssClosed = closeRss[rssMatched] == '\0';
      }
      const char* marker = inItem ? "</item>" : "<item>";
      if (inItem && validItem)
        validItem = item.length() < maxItemBytes && item.concat(byte);
      matched = byte == marker[matched] ? matched + 1 : byte == marker[0] ? 1 : 0;
      if (marker[matched]) continue;
      matched = 0;
      if (inItem && validItem && item.length() >= strlen(marker)) {
        ++items;
        considerNewsItem({item.c_str(), item.length() - strlen(marker)}, now, news, history, featured);
      }
      item.remove(0);
      inItem = !inItem;
      validItem = true;
    }
    return true;
  }

 private:
  static constexpr size_t maxFeedBytes = 128 * 1024, maxItemBytes = 4096;
  time_t now;
  DailyNewsList& news;
  const NewsReadHistory& history;
  bool featured;
  String item;
  size_t received = 0, matched = 0, items = 0;
  size_t rssMatched = 0;
  bool rssClosed = false;
  bool inItem = false, validItem = true;
};

bool readFeed(const char* host, const char* path, time_t now, DailyNewsList& out,
              const NewsReadHistory& history, bool featured) try {
  const std::lock_guard<std::mutex> lock(backgroundTlsMutex);
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(8);
  if (!client.connect(host, 443, 5000)) {
    char error[80] = {};
    const int tls = client.lastError(error, sizeof(error));
    Serial.printf("RSS %s TLS=%d heap=%lu largest=%lu\n", path, tls,
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(ESP.getMaxAllocHeap()));
    return false;
  }
  char request[256];
  const int length = snprintf(request, sizeof(request),
      "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: DeskBuddy/" DESKBUDDY_VERSION
      "\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n", path, host);
  if (length <= 0 || static_cast<size_t>(length) >= sizeof(request) ||
      client.write(reinterpret_cast<const uint8_t*>(request), length) != static_cast<size_t>(length)) return false;

  // Decode chunked, fixed-length and close-delimited responses without the
  // Arduino HTTPClient's extra 4 KiB heap allocation for each chunk.
  NewsFeedReader reader(now, out, history, featured);
  http_parser parser{};
  http_parser_init(&parser, HTTP_RESPONSE);
  parser.data = &reader;
  http_parser_settings callbacks{};
  callbacks.on_headers_complete = [](http_parser* p) { return p->status_code == 200 ? 0 : -1; };
  callbacks.on_body = [](http_parser* p, const char* data, size_t size) {
    return static_cast<NewsFeedReader*>(p->data)->consume(data, size) ? 0 : -1;
  };
  callbacks.on_message_complete = [](http_parser* p) {
    static_cast<NewsFeedReader*>(p->data)->complete = true;
    http_parser_pause(p, 1);
    return 0;
  };

  uint8_t buffer[512];
  const uint32_t started = millis();
  uint32_t lastByte = started;
  while (!reader.complete && millis() - lastByte < 10000 && millis() - started < 45000) {
    const int count = client.read(buffer, sizeof(buffer));
    if (count > 0) {
      lastByte = millis();
      http_parser_execute(&parser, &callbacks, reinterpret_cast<const char*>(buffer), count);
      if (HTTP_PARSER_ERRNO(&parser) != HPE_OK) break;
    } else if (!client.connected()) {
      http_parser_execute(&parser, &callbacks, nullptr, 0);
      break;
    } else {
      delay(2);
    }
  }
  Serial.printf("RSS %s HTTP=%u done=%d bytes=%u items=%u selected=%u\n",
                path, parser.status_code, reader.complete, static_cast<unsigned>(reader.byteCount()),
                static_cast<unsigned>(reader.itemCount()), out.count);
  return reader.complete && reader.isFeed();
} catch (const std::bad_alloc&) {
  Serial.println("RSS: low memory");
  return false;
}

}  // namespace

bool fetchDailyNews(DailyNewsList& out, const NewsReadHistory& history) {
  constexpr const char* feedsVi[] = {"/rss/tin-noi-bat.rss", "/rss/the-gioi.rss",
                                     "/rss/kinh-doanh.rss", "/rss/khoa-hoc-cong-nghe.rss"};
  constexpr const char* feedsEn[] = {"/rss/home.rss", "/rss/world.rss", "/rss/business.rss", "/rss/tech.rss"};
  const bool vietnamese = out.edition.language == UiLanguage::Vietnamese;
  const auto& feeds = vietnamese ? feedsVi : feedsEn;
  const char* host = vietnamese ? "vnexpress.net" : "e.vnexpress.net";
  bool received = false;
  for (unsigned i = 0; i < sizeof(feedsVi) / sizeof(feedsVi[0]); ++i) {
    if (readFeed(host, feeds[i], time(nullptr), out, history, i == 0)) received = true;
  }
  if (!received) out.count = 0;
  return received;
}
