#include "nest_music.h"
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

  bool exchange(const char* to, const char* channel, JsonDocument& request, JsonDocument& reply) {
    const int id = ++sequence;
    request["requestId"] = id;
    char json[512];
    if (measureJson(request) >= sizeof(json)) return false;
    serializeJson(request, json, sizeof(json));
    if (!send(to, channel, json)) return false;
    const auto start = millis();
    while (millis() - start < 2200) {
      uint8_t prefix[4];
      if (!readExact(prefix, 4, start)) return false;
      const uint32_t n = uint32_t(prefix[0]) << 24 | uint32_t(prefix[1]) << 16 |
                         uint32_t(prefix[2]) << 8 | prefix[3];
      if (!n || n > 65536) return false;
      std::unique_ptr<uint8_t[]> frame(new (std::nothrow) uint8_t[n]);
      if (!frame || !readExact(frame.get(), n, start)) return false;
      Message msg;
      if (!msg.decode({reinterpret_cast<const char*>(frame.get()), n})) continue;
      if (msg.dest != sender && msg.dest != "*") continue;
      if (msg.channel == heartbeat) {
        JsonDocument ping;
        if (!deserializeJson(ping, msg.payload.data(), msg.payload.size()) && ping["type"] == "PING")
          send(msg.source, heartbeat, R"({"type":"PONG"})");
        continue;
      }
      if (msg.source != to || msg.channel != channel) continue;
      if (deserializeJson(reply, msg.payload.data(), msg.payload.size(), DeserializationOption::Filter(filter))) return false;
      if (reply["requestId"].as<int>() == id) return true;
    }
    return false;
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
  bool readExact(uint8_t* out, size_t n, uint32_t start) {
    while (n && millis() - start < 2200) {
      const int ready = socket.available();
      if (ready <= 0) {
        if (!socket.connected()) return false;
        delay(2);
        continue;
      }
      const int got = socket.read(out, std::min(n, size_t(ready)));
      if (got <= 0) return false;
      out += got; n -= got;
    }
    return !n;
  }
};

template<size_t N>
void copyText(char (&out)[N], const char* text) {
  size_t n = std::min(strlen(text), N - 1);
  while (n && (static_cast<uint8_t>(text[n]) & 0xC0) == 0x80) --n;
  memcpy(out, text, n);
  out[n] = '\0';
}

uint32_t sessionKey(const char* id, const char* app, uint32_t mediaId) {
  uint32_t h = 2166136261U;
  for (const auto* str : {id, app})
    for (const char* s = str; *s; ++s) h = (h ^ uint8_t(*s)) * 16777619U;
  h ^= mediaId;
  return h ? h : 1;
}
}  // namespace

bool readNestMusic(const MusicRequest& req, MusicState& state) {
  static Endpoint endpoint;
  static uint32_t searchedAt = 0;
  static bool searched = false;
  state = {};
  const bool control = req.action != MusicAction::Status;
  const auto now = millis();
  if (control && now - req.queuedAt >= 5000) return false;
  if (!searched || now - searchedAt >= (endpoint.ip ? 120000U : 30000U)) {
    endpoint = findMini();
    searched = true;
    searchedAt = now;
  }
  if (!endpoint.ip) return !control;
  Cast cast;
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
  if (!cast.join(receiver) || !cast.exchange(receiver, device, q, r) || r["type"] != "RECEIVER_STATUS") return false;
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
        if (strlen(to) > 128 || strlen(session) > 128) return false;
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
  auto status = r["status"][0];
  const bool playing = status["playerState"] == "PLAYING";
  if (!playing && status["playerState"] != "PAUSED") return !control;
  const uint32_t id = status["mediaSessionId"] | 0U;
  if (!id) return !control;
  state.session = sessionKey(endpoint.id, appId.c_str(), id);
  state.playing = playing;
  state.sampledAt = millis();
  const uint32_t flags = status["supportedMediaCommands"] | 0U;
  state.canPause = flags & 1;
  // Nest Mini's Bluetooth receiver advertises the legacy skip bits but
  // accepts the same QUEUE_UPDATE jump commands as a Cast queue.
  state.previous = flags & ((1U << 5) | (1U << 7));
  state.next = flags & ((1U << 4) | (1U << 6));
  auto meta = status["media"]["metadata"];
  copyText(state.title, meta["title"] | "");
  copyText(state.artist, meta["artist"] | (meta["albumArtist"] | ""));
  if (!control) return true;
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
  const auto updated = r["status"][0];
  if (updated["mediaSessionId"] == id && updated["playerState"] == "PAUSED") state.playing = false;
  if (updated["mediaSessionId"] == id && updated["playerState"] == "PLAYING") state.playing = true;
  if (!updated || updated["playerState"] == "IDLE") state = {};
  return true;
}
