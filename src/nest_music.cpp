#include "nest_music.h"
#include "music_text.h"
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <mdns.h>
#include <algorithm>
#include <memory>
#include <string>
#include <string_view>

namespace {
constexpr char receiver[] = "receiver-0", sender[] = "sender-deskbuddy";
constexpr char connection[] = "urn:x-cast:com.google.cast.tp.connection";
constexpr char heartbeat[] = "urn:x-cast:com.google.cast.tp.heartbeat";
constexpr char device[] = "urn:x-cast:com.google.cast.receiver";
constexpr char media[] = "urn:x-cast:com.google.cast.media";

struct Endpoint {
  uint32_t ip = 0;
  uint16_t port = 0;
  char id[48]{};
};

Endpoint findMini() {
  Endpoint target;
  mdns_result_t* results = nullptr;
  if (mdns_query_ptr("_googlecast", "_tcp", 1000, 16, &results) != ESP_OK) return target;
  for (auto* r = results; r; r = r->next) {
    const char *model = "", *id = "";
    for (size_t i = 0; i < r->txt_count; ++i) {
      const auto& item = r->txt[i];
      if (!item.key || !item.value) continue;
      if (!strcmp(item.key, "md")) model = item.value;
      if (!strcmp(item.key, "id")) id = item.value;
    }
    if (strcmp(model, "Google Nest Mini") || !*id || !r->port) continue;
    for (auto* addr = r->addr; addr; addr = addr->next) {
      if (addr->addr.type != MDNS_IP_PROTOCOL_V4) continue;
      if (target.ip && strcmp(target.id, id)) {
        mdns_query_results_free(results);
        return {};  // Ambiguous target. Never control a different room by chance.
      }
      target.ip = addr->addr.u_addr.ip4.addr;
      target.port = r->port;
      strlcpy(target.id, id, sizeof(target.id));
      break;
    }
  }
  mdns_query_results_free(results);
  return target;
}

// CastMessage is a protobuf envelope around the UTF-8 namespace and JSON payload.
void appendString(std::string& out, uint8_t tag, std::string_view value) {
  out.push_back(tag);
  size_t n = value.size();
  while (n >= 128) { out.push_back(static_cast<char>((n & 127) | 128)); n >>= 7; }
  out.push_back(static_cast<char>(n));
  out.append(value.data(), value.size());
}

bool varint(std::string_view& bytes, uint32_t& n) {
  n = 0;
  for (unsigned shift = 0; shift <= 28 && !bytes.empty(); shift += 7) {
    const auto b = static_cast<uint8_t>(bytes.front());
    bytes.remove_prefix(1);
    if (shift == 28 && b > 15) return false;
    n |= uint32_t(b & 127) << shift;
    if (!(b & 128)) return true;
  }
  return false;
}

struct Message {
  std::string_view source, dest, channel, payload;
  bool decode(std::string_view bytes) {
    while (!bytes.empty()) {
      uint32_t key, n;
      if (!varint(bytes, key) || !varint(bytes, n)) return false;
      if ((key & 7) == 0) continue;
      if ((key & 7) != 2 || n > bytes.size()) return false;
      const auto value = bytes.substr(0, n);
      bytes.remove_prefix(n);
      switch (key >> 3) {
        case 2: source = value; break;
        case 3: dest = value; break;
        case 4: channel = value; break;
        case 6: payload = value; break;
      }
    }
    return !payload.empty();
  }
};

enum class Incoming { Waiting, Ignored, Ready, Failed };

class Cast {
 public:
  WiFiClientSecure socket;
  bool send(std::string_view to, const char* channel, const char* json) {
    std::string body("\x08\x00", 2);
    appendString(body, 18, sender);
    appendString(body, 26, to);
    appendString(body, 34, channel);
    body.append("\x28\x00", 2);
    appendString(body, 50, json);
    const size_t n = body.size();
    const uint8_t length[] = {0, 0, uint8_t(n >> 8), uint8_t(n)};
    return socket.write(length, 4) == 4 &&
           socket.write(reinterpret_cast<const uint8_t*>(body.data()), n) == n;
  }

  bool join(const char* to) {
    return send(to, connection, R"({"type":"CONNECT","origin":{}})");
  }

  bool requestMediaStatus(const char* transport, uint32_t mediaId) {
    char json[96];
    snprintf(json, sizeof(json), R"({"type":"GET_STATUS","requestId":%d,"mediaSessionId":%lu})",
             ++sequence, static_cast<unsigned long>(mediaId));
    return send(transport, media, json);
  }

  bool exchange(const char* to, const char* channel, JsonDocument& request, JsonDocument& reply) {
    const int id = ++sequence;
    request["requestId"] = id;
    char json[512];
    if (measureJson(request) >= sizeof(json)) return false;
    serializeJson(request, json, sizeof(json));
    if (!send(to, channel, json)) return false;
    const auto start = millis();
    while (millis() - start < 2200) {
      Message msg;
      std::unique_ptr<uint8_t[]> payload;
      const auto result = receive(msg, payload);
      if (result == Incoming::Failed) return false;
      if (result == Incoming::Waiting) delay(2);
      if (result != Incoming::Ready) continue;
      if (msg.source != to || msg.channel != channel) continue;
      if (!parse(msg, reply)) return false;
      if (reply["requestId"].as<int>() == id) return true;
    }
    return false;
  }

  // A TCP frame can span several network ticks. Never wait for missing
  // bytes here: the same reader services both replies and unsolicited events.
  Incoming receive(Message& msg, std::unique_ptr<uint8_t[]>& storage) {
    if (headerUsed && millis() - frameStarted >= 2200) return Incoming::Failed;
    int ready = socket.available();
    if (ready <= 0) return socket.connected() ? Incoming::Waiting : Incoming::Failed;
    if (headerUsed < sizeof(header)) {
      if (!headerUsed) frameStarted = millis();
      const int n = socket.read(header + headerUsed, std::min(size_t(ready), sizeof(header) - headerUsed));
      if (n <= 0) return Incoming::Failed;
      headerUsed += n;
      if (headerUsed < sizeof(header)) return Incoming::Waiting;
      length = uint32_t(header[0]) << 24 | uint32_t(header[1]) << 16 | uint32_t(header[2]) << 8 | header[3];
      if (!length || length > 65536) return Incoming::Failed;
      frame.reset(new (std::nothrow) uint8_t[length]);
      if (!frame) return Incoming::Failed;
      used = 0;
      ready -= n;
    }
    if (!ready) return Incoming::Waiting;
    const int n = socket.read(frame.get() + used, std::min(size_t(ready), length - used));
    if (n <= 0) return Incoming::Failed;
    used += n;
    if (used < length) return Incoming::Waiting;
    headerUsed = 0;
    storage = std::move(frame);
    if (!msg.decode({reinterpret_cast<const char*>(storage.get()), length}) ||
        (msg.dest != sender && msg.dest != "*")) return Incoming::Ignored;
    if (msg.channel != heartbeat) return Incoming::Ready;
    JsonDocument ping;
    if (!deserializeJson(ping, msg.payload.data(), msg.payload.size()) && ping["type"] == "PING" &&
        !send(msg.source, heartbeat, R"({"type":"PONG"})")) return Incoming::Failed;
    return Incoming::Ignored;
  }

  bool parse(const Message& msg, JsonDocument& doc) {
    return !deserializeJson(doc, msg.payload.data(), msg.payload.size(), DeserializationOption::Filter(filter));
  }

  Cast() { receiverFilter(); }
  void receiverFilter() {
    filter.clear();
    filter["type"] = filter["requestId"] = true;
    auto receiverStatus = filter["status"].to<JsonObject>();
    receiverStatus["volume"]["level"] = true;
    receiverStatus["volume"]["controlType"] = true;
    auto app = receiverStatus["applications"][0].to<JsonObject>();
    app["sessionId"] = app["transportId"] = app["namespaces"][0]["name"] = true;
  }
  void mediaFilter() {
    filter["status"].clear();
    auto status = filter["status"][0].to<JsonObject>();
    status["mediaSessionId"] = status["playerState"] = status["supportedMediaCommands"] = true;
    auto metadata = status["media"]["metadata"].to<JsonObject>();
    metadata["title"] = metadata["artist"] = metadata["albumArtist"] = true;
  }
 private:
  int sequence = 0;
  JsonDocument filter;
  uint8_t header[4]{};
  size_t headerUsed = 0, length = 0, used = 0;
  uint32_t frameStarted = 0;
  std::unique_ptr<uint8_t[]> frame;
};

uint32_t sessionKey(const char* id, const char* app, uint32_t mediaId) {
  uint32_t h = 2166136261U;
  for (const auto* str : {id, app})
    for (const char* s = str; *s; ++s) h = (h ^ uint8_t(*s)) * 16777619U;
  h ^= mediaId;
  return h ? h : 1;
}

void applyMedia(JsonObjectConst status, MusicState& state) {
  if (status["playerState"] == "PLAYING") state.playing = true;
  if (status["playerState"] == "PAUSED") state.playing = false;
  if (status["supportedMediaCommands"].is<uint32_t>()) {
    const uint32_t flags = status["supportedMediaCommands"];
    state.canPause = flags & 1;
    // Bluetooth receivers advertise legacy skip bits for QUEUE_UPDATE.
    state.previous = flags & ((1U << 5) | (1U << 7));
    state.next = flags & ((1U << 4) | (1U << 6));
  }
  // A Cast status broadcast may contain only the fields that changed.
  JsonObjectConst meta = status["media"]["metadata"];
  const char* title = meta["title"];
  if (title && (*title || state.playing)) music_text::copy(state.title, title);
  if (meta["artist"].is<const char*>() || meta["albumArtist"].is<const char*>())
    music_text::copy(state.artist, meta["artist"] | (meta["albumArtist"] | ""));
  state.sampledAt = millis();
}
}  // namespace

class NestMusicStream {
 public:
  Cast cast;
  std::string transport;
  uint32_t mediaId = 0;
};

bool refreshNestMusic(NestMusicStream& stream) {
  return stream.cast.requestMediaStatus(stream.transport.c_str(), stream.mediaId);
}

void closeNestMusic(NestMusicStream*& stream) {
  delete stream;
  stream = nullptr;
}

MusicEvent receiveNestMusic(NestMusicStream& stream, MusicState& state) {
  auto& cast = stream.cast;
  for (unsigned i = 0; i < 4; ++i) {
    Message msg;
    std::unique_ptr<uint8_t[]> storage;
    const auto result = cast.receive(msg, storage);
    if (result == Incoming::Failed) return MusicEvent::Reconnect;
    if (result == Incoming::Waiting) break;
    if (result != Incoming::Ready) continue;
    if (msg.source != stream.transport && msg.source != receiver) continue;
    JsonDocument doc;
    if (msg.channel == connection) {
      if (!deserializeJson(doc, msg.payload.data(), msg.payload.size()) && doc["type"] == "CLOSE")
        return MusicEvent::Reconnect;
    } else if (msg.source == receiver && msg.channel == device) {
      cast.receiverFilter();
      if (!cast.parse(msg, doc)) return MusicEvent::Reconnect;
      if (doc["type"] != "RECEIVER_STATUS") continue;
      bool sameApp = false;
      for (JsonObjectConst app : doc["status"]["applications"].as<JsonArrayConst>())
        if (app["transportId"] == stream.transport.c_str()) sameApp = true;
      if (!sameApp) return MusicEvent::Reconnect;
      auto volume = doc["status"]["volume"];
      if (volume["level"].is<float>()) {
        const int level = volume["controlType"] == "fixed" ? -1 :
            constrain(int(lroundf(volume["level"].as<float>() * 100)), 0, 100);
        if (state.volume != level) {
          state.volume = level;
          return MusicEvent::Updated;
        }
      }
    } else if (msg.source == stream.transport && msg.channel == media) {
      cast.mediaFilter();
      if (!cast.parse(msg, doc)) return MusicEvent::Reconnect;
      if (doc["type"] != "MEDIA_STATUS" || !doc["status"].is<JsonArrayConst>()) continue;
      const JsonArrayConst statuses = doc["status"];
      if (!statuses.size()) { state = {}; return MusicEvent::Updated; }
      JsonObjectConst status = statuses[0];
      if (!status) return MusicEvent::Reconnect;
      if (status["mediaSessionId"] != stream.mediaId) return MusicEvent::Reconnect;
      if (status["playerState"] == "IDLE") { state = {}; return MusicEvent::Updated; }
      applyMedia(status, state);
      return MusicEvent::Updated;
    }
  }
  return MusicEvent::None;
}

bool readNestMusic(const MusicRequest& req, MusicState& state, NestMusicStream** stream) {
  static Endpoint endpoint;
  static uint32_t searchedAt = 0;
  static bool searched = false;
  state = {};
  const bool control = req.action != MusicAction::Status;
  const auto now = millis();
  if (control && now - req.queuedAt >= 5000) return false;
  if (req.refreshDiscovery || !searched || now - searchedAt >= (endpoint.ip ? 120000U : 30000U)) {
    endpoint = findMini();
    searched = true;
    searchedAt = now;
  }
  if (!endpoint.ip) return false;
  std::unique_ptr<NestMusicStream> channel(new (std::nothrow) NestMusicStream);
  if (!channel) return false;
  Cast& cast = channel->cast;
  // Cast receivers use device certificates rather than public Web PKI.
  cast.socket.setInsecure();
  cast.socket.setHandshakeTimeout(2);
  if (!cast.socket.connect(IPAddress(endpoint.ip), endpoint.port, 1200)) {
    endpoint = {};
    searched = false;
    return false;
  }
  JsonDocument q, r;
  q["type"] = "GET_STATUS";
  if (!cast.join(receiver) || !cast.exchange(receiver, device, q, r) ||
      r["type"] != "RECEIVER_STATUS" || !r["status"].is<JsonObjectConst>()) return false;
  auto volume = r["status"]["volume"];
  if (volume["level"].is<float>() && volume["controlType"] != "fixed")
    state.volume = constrain(int(lroundf(volume["level"].as<float>() * 100)), 0, 100);
  std::string transport, appId;
  const JsonArrayConst apps = r["status"]["applications"];
  for (JsonObjectConst app : apps) {
    const JsonArrayConst namespaces = app["namespaces"];
    for (JsonObjectConst ns : namespaces) {
      if (ns["name"] == media) {
        const char* to = app["transportId"] | "";
        const char* session = app["sessionId"] | "";
        if (!*to || !*session || strlen(to) > 128 || strlen(session) > 128) return false;
        transport = to;
        appId = session;
        break;
      }
    }
    if (!transport.empty()) break;
  }
  if (transport.empty() || appId.empty()) return !control;
  cast.mediaFilter();
  if (!cast.join(transport.c_str()) || !cast.exchange(transport.c_str(), media, q, r) || r["type"] != "MEDIA_STATUS") return false;
  const JsonArrayConst statuses = r["status"];
  if (!statuses) return false;
  if (!statuses.size()) return !control;
  auto status = statuses[0];
  if (status["playerState"] == "IDLE") return !control;
  const bool playing = status["playerState"] == "PLAYING";
  if (!playing && status["playerState"] != "PAUSED") return false;
  const uint32_t id = status["mediaSessionId"] | 0U;
  if (!id) return false;
  state.session = sessionKey(endpoint.id, appId.c_str(), id);
  applyMedia(status, state);
  if (!control) {
    if (stream) {
      channel->transport = std::move(transport);
      channel->mediaId = id;
      *stream = channel.release();
    }
    return true;
  }
  if (state.session != req.session || millis() - req.queuedAt >= 5000) return false;

  q.clear();
  if (req.action == MusicAction::Louder || req.action == MusicAction::Quieter) {
    if (state.volume < 0) return false;
    const int target = constrain(state.volume + (req.action == MusicAction::Louder ? 5 : -5), 0, 100);
    q["type"] = "SET_VOLUME";
    q["volume"]["level"] = target / 100.0f;
    cast.receiverFilter();
    if (!cast.exchange(receiver, device, q, r) || r["type"] != "RECEIVER_STATUS") return false;
    const auto level = r["status"]["volume"]["level"];
    if (level.is<float>()) state.volume = constrain(int(lroundf(level.as<float>() * 100)), 0, 100);
    return true;
  }
  q["sessionId"] = appId.c_str();
  q["mediaSessionId"] = id;
  switch (req.action) {
    case MusicAction::Play: if (playing) return false; q["type"] = "PLAY"; break;
    case MusicAction::Pause: if (!playing || !state.canPause) return false; q["type"] = "PAUSE"; break;
    case MusicAction::Previous: case MusicAction::Next:
      if (req.action == MusicAction::Next ? !state.next : !state.previous) return false;
      q["type"] = "QUEUE_UPDATE"; q["jump"] = req.action == MusicAction::Next ? 1 : -1; break;
    default: return false;
  }
  if (!cast.exchange(transport.c_str(), media, q, r) || r["type"] != "MEDIA_STATUS") return false;
  const JsonArrayConst replyStatuses = r["status"];
  if (!replyStatuses) return false;
  if (!replyStatuses.size()) { state = {}; return true; }
  const JsonObjectConst updated = replyStatuses[0];
  if (!updated) return false;
  if (updated["mediaSessionId"] == id && updated["playerState"] == "PAUSED") state.playing = false;
  if (updated["mediaSessionId"] == id && updated["playerState"] == "PLAYING") state.playing = true;
  if (updated["playerState"] == "IDLE") state = {};
  return true;
}
