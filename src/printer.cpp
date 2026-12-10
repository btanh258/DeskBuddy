#include "data.h"
#include "background_tls.h"
#include "bounded_http_client.h"
#include "device_config.h"
#include "printer_power.h"
#include "printer_phase.h"
#include "sim_clock.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include <strings.h>
#include <ctype.h>
#include <new>
#include <optional>

namespace {

struct CrealityStatus {
  bool valid = false, phaseKnown = false;
  const char* phase = nullptr;
  std::optional<uint32_t> errorCode;
};

CrealityStatus crealityStatus(JsonObjectConst snapshot) {
  CrealityStatus report;
  report.valid = snapshot["state"].is<int>();
  const int state = snapshot["state"] | -1;
  const int step = snapshot["selfTestStep"] | -1;
  report.phase = crealityPrintPhase(state, step);
  report.phaseKnown = (state != 1 && state != 9) || step == 0 || report.phase;
  const auto code = snapshot["err"]["errcode"];
  if (code.is<uint32_t>()) report.errorCode = code.as<uint32_t>();
  return report;
}

// Only a valid vendor snapshot can clear a previously reported fault.
uint32_t crealityError = 0;

// The configured host is fixed until reboot. Remember support through deep sleep and updates.
bool knownCrealityHost(bool observed) {
  static bool loaded = false, known = false;
  if (!loaded || (observed && !known)) {
    Preferences prefs;
    if (prefs.begin("deskbuddy", false)) {
      const char* host = deviceConfig().printerHost;
      if (!loaded) known = prefs.getString("creality_host") == host;
      if (observed && !known) prefs.putString("creality_host", host);
      prefs.end();
    }
    loaded = true;
    known |= observed;
  }
  return known;
}

void formatCrealityError(PrinterData& out) {
  snprintf(out.message, sizeof(out.message), "Creality %lu", static_cast<unsigned long>(crealityError));
}

// The LAN service sends a JSON snapshot on connect. Read just that first text
// frame. The host can send several KiB of unrelated printer settings.
class CrealitySnapshot {
 public:
  CrealityStatus read(const char* host) {
    if (!client.connect(host, 9999, 650) || !upgrade(host)) return {};
    // The printer sends one unmasked, unfragmented text frame on connection.
    if (nextByte() != 0x81) return {};
    int size = nextByte();
    if (size == 126) {
      const int high = nextByte();
      const int low = nextByte();
      if (high < 0 || low < 0) return {};
      size = high * 256 + low;
    } else if (size >= 127) return {};
    if (size <= 0 || size > 16384) return {};
    remaining = size;
    JsonDocument filter, snapshot;
    filter["state"] = true;
    filter["selfTestStep"] = true;
    filter["err"]["errcode"] = true;
    if (deserializeJson(snapshot, *this, DeserializationOption::Filter(filter))) return {};
    return crealityStatus(snapshot.as<JsonObjectConst>());
  }

  int read() {
    if (!remaining) return -1;
    --remaining;
    return nextByte();
  }

  size_t readBytes(char* dest, size_t count) {
    size_t used = 0;
    while (used < count) {
      const int byte = read();
      if (byte < 0) break;
      dest[used++] = static_cast<char>(byte);
    }
    return used;
  }

 private:
  WiFiClient client;
  uint32_t started = millis();
  uint8_t buffer[256];
  int offset = 0, count = 0;
  int remaining = 0;

  int nextByte() {
    while (offset >= count) {
      if (millis() - started >= 1500) return -1;
      count = client.read(buffer, sizeof(buffer));
      offset = 0;
      if (count > 0) break;
      if (!client.connected()) return -1;
      delay(1);
    }
    return buffer[offset++];
  }

  bool upgrade(const char* host) {
    uint8_t nonce[16], digest[20];
    esp_fill_random(nonce, sizeof(nonce));
    char challenge[64] = {};
    uint8_t accept[32] = {};
    size_t length = 0;
    if (mbedtls_base64_encode(reinterpret_cast<uint8_t*>(challenge), sizeof(challenge),
                              &length, nonce, sizeof(nonce)) != 0) return false;
    if (!client.printf("GET / HTTP/1.1\r\nHost: %s:9999\r\nConnection: Upgrade\r\n"
                       "Upgrade: websocket\r\nSec-WebSocket-Version: 13\r\n"
                       "Sec-WebSocket-Key: %s\r\n\r\n", host, challenge)) return false;
    strlcat(challenge, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", sizeof(challenge));
    if (mbedtls_sha1(reinterpret_cast<const uint8_t*>(challenge), strlen(challenge), digest) ||
        mbedtls_base64_encode(accept, sizeof(accept), &length, digest, sizeof(digest))) return false;
    bool first = true, authenticated = false, upgradeHeader = false;
    char line[256];
    size_t used = 0;
    for (unsigned i = 0; i < 2048; ++i) {
      const int byte = nextByte();
      if (byte < 0) return false;
      if (byte == '\r') continue;
      if (byte != '\n') {
        if (used + 1 >= sizeof(line)) return false;
        line[used++] = static_cast<char>(byte);
        continue;
      }
      line[used] = 0;
      if (first) {
        if (strncmp(line, "HTTP/1.1 101 ", 13)) return false;
        first = false;
      } else if (!used) return authenticated && upgradeHeader;
      else if (char* value = strchr(line, ':')) {
        *value++ = 0;
        while (*value == ' ' || *value == '\t') ++value;
        if (!strcasecmp(line, "Sec-WebSocket-Accept"))
          authenticated = !strcmp(value, reinterpret_cast<const char*>(accept));
        if (!strcasecmp(line, "Upgrade")) upgradeHeader = !strcasecmp(value, "websocket");
      }
      used = 0;
    }
    return false;
  }
};

struct PrinterConnection {
  BoundedHttpClient<WiFiClient> plain;
  std::unique_lock<std::mutex> tlsLock{backgroundTlsMutex, std::defer_lock};
  std::optional<BoundedHttpClient<WiFiClientSecure>> secure;
  HTTPClient http;

  bool open(const String& path, bool finalRead = false) {
    if (!printerConfigured()) return false;
    const auto& config = deviceConfig();
    const auto& access = integrationConfig();
    http.useHTTP10(true);
    http.setConnectTimeout(finalRead ? 800 : 1800);
    http.setTimeout(finalRead ? 800 : 2500);
    const String endpoint = String(config.printerHost) + ":" + String(config.printerPort) + path;
    if (access.printerTls) {
      if (!clockReady()) return false;
      if (!secure) {
        if (!tlsLock.try_lock()) return false;
        secure.emplace();
        secure->setHandshakeTimeout(finalRead ? 1 : 4);
        if (*access.printerCa) secure->setCACert(access.printerCa);
        else secure->useBuiltinCACertBundle();
      }
      secure->startRequest(finalRead ? 2500 : 9000);
      if (!http.begin(*secure, "https://" + endpoint)) return false;
      if (*access.printerApiKey) http.addHeader("X-Api-Key", access.printerApiKey);
    } else {
      plain.startRequest(finalRead ? 2500 : 6000);
      if (!http.begin(plain, "http://" + endpoint)) return false;
    }
    http.addHeader("Cache-Control", "no-cache, no-store");
    return true;
  }
};

bool authFailure(int code, PrinterData& out) {
  if (code != HTTP_CODE_UNAUTHORIZED && code != HTTP_CODE_FORBIDDEN) return false;
  out.issue = PrinterIssue::Unauthorized;
  return true;
}

float positive(JsonVariantConst value) {
  const float result = value.is<float>() ? value.as<float>() : -1;
  return isfinite(result) && result >= 0 ? result : -1;
}

float fraction(JsonVariantConst value) {
  const float result = positive(value);
  return result <= 1 ? result : -1;
}

String encodePath(const char* path, bool keepSlashes) {
  static constexpr char hex[] = "0123456789ABCDEF";
  String encoded;
  for (const auto* p = reinterpret_cast<const unsigned char*>(path); *p; ++p) {
    const unsigned char c = *p;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~' ||
        (keepSlashes && c == '/')) {
      encoded += static_cast<char>(c);
    } else {
      encoded += '%';
      encoded += hex[c >> 4];
      encoded += hex[c & 15];
    }
  }
  return encoded;
}

struct Metadata {
  float grams = -1, seconds = -1;
  int layers = -1;
};

bool readMetadata(const char* filename, Metadata& meta) {
  PrinterConnection connection;
  auto& http = connection.http;
  const String path = String("/server/files/metadata?filename=") + encodePath(filename, false);
  if (!connection.open(path) || http.GET() != HTTP_CODE_OK) return false;
  JsonDocument filter;
  filter["result"]["filament_weight_total"] = true;
  filter["result"]["estimated_time"] = true;
  filter["result"]["layer_count"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) return false;
  const auto result = doc["result"];
  if (!result.is<JsonObjectConst>()) return false;
  meta.grams = positive(result["filament_weight_total"]);
  meta.seconds = positive(result["estimated_time"]);
  meta.layers = result["layer_count"] | -1;
  return true;
}

void readTailLine(const char* line, Metadata& meta) {
  static constexpr char Grams[] = "; total filament used [g] = ";
  static constexpr char Layers[] = "; total layers count = ";
  static constexpr char Estimate[] = "; estimated printing time (normal mode) = ";
  if (meta.grams < 0 && strncmp(line, Grams, sizeof(Grams) - 1) == 0) {
    char* end = nullptr;
    const auto* start = line + sizeof(Grams) - 1;
    const float value = strtof(start, &end);
    if (end != start && isfinite(value) && value >= 0) meta.grams = value;
  } else if (meta.layers <= 0 && strncmp(line, Layers, sizeof(Layers) - 1) == 0) {
    char* end = nullptr;
    const auto* start = line + sizeof(Layers) - 1;
    const long value = strtol(start, &end, 10);
    if (end != start && value > 0 && value <= 100000) meta.layers = value;
  } else if (meta.seconds <= 0 && strncmp(line, Estimate, sizeof(Estimate) - 1) == 0) {
    float seconds = 0;
    const char* p = line + sizeof(Estimate) - 1;
    while (isspace(static_cast<unsigned char>(*p))) ++p;
    while (*p >= '0' && *p <= '9') {
      char* end = nullptr;
      const float value = strtof(p, &end);
      switch (*end) {
        case 'd': seconds += value * 86400; break;
        case 'h': seconds += value * 3600; break;
        case 'm': seconds += value * 60; break;
        case 's': seconds += value; break;
        default: return;
      }
      p = end + 1;
      while (isspace(static_cast<unsigned char>(*p))) ++p;
    }
    if (!*p && isfinite(seconds) && seconds > 0) meta.seconds = seconds;
  }
}

// Some Creality builds do not parse the slicer's footer. Get only the suffix,
// require a partial response, and scan it in small chunks without storing G-code.
bool readGcodeTail(const char* filename, Metadata& meta) {
  constexpr int TailBytes = 65536;
  PrinterConnection connection;
  auto& http = connection.http;
  const String path = String("/server/files/gcodes/") + encodePath(filename, true);
  if (!connection.open(path)) return false;
  http.addHeader("Range", "bytes=-65536");
  const int code = http.GET();
  if (code == HTTP_CODE_OK || code == 416) return true;  // No usable range. Never download the whole file.
  if (code != 206) return false;
  int remaining = http.getSize();
  if (remaining <= 0 || remaining > TailBytes) return false;

  auto& stream = http.getStream();
  char line[192];
  uint8_t chunk[512];
  size_t length = 0;
  bool overflow = false;
  const auto started = millis();
  while (remaining > 0 && millis() - started < 4000) {
    const int available = stream.available();
    if (available <= 0) {
      if (!stream.connected()) break;
      delay(5);
      continue;
    }
    const int count = stream.read(chunk, min(remaining, min(available, static_cast<int>(sizeof(chunk)))));
    if (count <= 0) break;
    remaining -= count;
    for (int i = 0; i < count; ++i) {
      const char c = chunk[i];
      if (c == '\n') {
        if (!overflow) {
          line[length] = '\0';
          readTailLine(line, meta);
          if (meta.grams >= 0 && meta.seconds > 0 && meta.layers > 0) return true;
        }
        length = 0;
        overflow = false;
      } else if (!overflow && c != '\r') {
        if (length + 1 < sizeof(line)) line[length++] = c;
        else overflow = true;
      }
    }
  }
  if (remaining == 0 && length && !overflow) {
    line[length] = '\0';
    readTailLine(line, meta);
  }
  return remaining == 0;
}

void copyMessage(char* dest, size_t capacity, const char* value) {
  size_t length = 0;
  while (*value && length + 1 < capacity) {
    const char c = *value++;
    if ((c == '\r' || c == '\n' || c == '\t') && length && dest[length - 1] != ' ') {
      dest[length++] = ' ';
    } else if (c >= ' ' || static_cast<unsigned char>(c) >= 128) {
      dest[length++] = c;
    }
  }
  while (length && dest[length - 1] == ' ') --length;
  dest[length] = '\0';
}

const char* vendorError(JsonVariantConst error) {
  if (error.is<const char*>()) return error.as<const char*>();
  if (error["message"].is<const char*>()) return error["message"].as<const char*>();
  if (error["msg"].is<const char*>()) return error["msg"].as<const char*>();
  if (error["code"].is<const char*>()) return error["code"].as<const char*>();
  return "";
}

bool wiping(const char* message) {
  char lowercase[88];
  size_t i = 0;
  for (; message[i] && i + 1 < sizeof(lowercase); ++i)
    lowercase[i] = tolower(static_cast<unsigned char>(message[i]));
  lowercase[i] = '\0';
  return strstr(lowercase, "wip") || strstr(lowercase, "clean nozzle") ||
         strstr(lowercase, "nozzle clean");
}

bool printerStatus(PrinterConnection& connection, PrinterData& out) {
  auto& http = connection.http;
  if (!connection.open("/printer/info")) return false;
  const int code = http.GET();
  if (authFailure(code, out) || code != HTTP_CODE_OK) return false;
  JsonDocument filter, doc;
  filter["result"]["state"] = true;
  filter["result"]["state_message"] = true;
  if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) return false;
  const auto status = doc["result"];
  const char* state = status["state"] | "";
  if (!*state) return false;
  out = {};
  strlcpy(out.state, state, sizeof(out.state));
  out.error = strcmp(state, "shutdown") == 0 || strcmp(state, "error") == 0;
  if (strcmp(state, "ready") != 0)
    copyMessage(out.message, sizeof(out.message), status["state_message"] | "");
  else if (crealityError) {
    out.error = true;
    strlcpy(out.state, "error", sizeof(out.state));
    formatCrealityError(out);
  }
  out.ok = true;
  return true;
}

}  // namespace

bool fetchPrinterMetadata(const String& path, PrinterData& out, PrinterMetadataStep step) try {
  Metadata meta{out.modelGrams, out.estTime, out.totalLayer};
  bool completed;
  if (step == PrinterMetadataStep::Lookup) {
    Metadata info;
    completed = readMetadata(path.c_str(), info);
    if (completed) {
      if (info.grams >= 0) meta.grams = info.grams;
      if (info.seconds > 0) meta.seconds = info.seconds;
      if (info.layers > 0) meta.layers = info.layers;
    }
  } else {
    completed = readGcodeTail(path.c_str(), meta);
  }
  out.modelGrams = meta.grams;
  out.estTime = meta.seconds;
  out.totalLayer = meta.layers;
  return completed;
} catch (const std::bad_alloc&) {
  Serial.println("Printer metadata skipped: low memory");
  return false;
}

bool fetchHistoryJob(const String& path, PrinterJobId& out, bool cancelled) try {
  PrinterConnection connection;
  auto& http = connection.http;
  if (!connection.open("/server/history/list?limit=1&order=desc") ||
      http.GET() != HTTP_CODE_OK) return false;
  JsonDocument filter, doc;
  const auto entry = filter["result"]["jobs"][0];
  entry["job_id"] = true;
  entry["filename"] = true;
  entry["status"] = true;
  entry["start_time"] = true;
  if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) return false;
  const auto job = doc["result"]["jobs"][0];
  const char* id = job["job_id"] | "";
  const double start = job["start_time"] | 0.0;
  const char* status = job["status"] | "";
  const bool expected = cancelled ? (!strcmp(status, "cancelled") || !strcmp(status, "canceled")) :
                                    !strcmp(status, "in_progress");
  if (!*id || strlen(id) >= sizeof(out.id) || !isfinite(start) || start <= 0 ||
      path != (job["filename"] | "") || !expected)
    return false;
  strlcpy(out.id, id, sizeof(out.id));
  out.start = start;
  return true;
} catch (const std::bad_alloc&) {
  return false;
}

bool printerConfigured() {
  return integrationConfig().printerEnabled && *deviceConfig().printerHost;
}

bool fetchPrinter(PrinterData& out, PrinterFile& file, PrinterRead kind) try {
  const bool finalRead = kind == PrinterRead::BeforeSleep;
  file = {};
  static constexpr char path[] =
      "/printer/objects/query?print_stats&virtual_sdcard&display_status&webhooks"
      "&idle_timeout&gcode_move&extruder&heater_bed&fan&output_pin%20fan0&gcode_macro%20START_PRINT=prepare";
  if (!printerConfigured()) {
    out.issue = PrinterIssue::NotConfigured;
    return false;
  }
  PrinterConnection connection;
  auto& http = connection.http;
  if (!connection.open(path, finalRead)) return false;
#ifdef DESKBUDDY_WOKWI
  const char* headers[] = {"Date"};
  http.collectHeaders(headers, 1);
#endif
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    return !authFailure(code, out) && !finalRead && code > 0 && printerStatus(connection, out);
  }
#ifdef DESKBUDDY_WOKWI
  seedSimulatorClock(http.header("Date").c_str());
#endif

  JsonDocument filter;
  filter["result"]["eventtime"] = true;
  auto statusFilter = filter["result"]["status"];
  statusFilter["print_stats"] = true;
  auto sdFilter = statusFilter["virtual_sdcard"];
  sdFilter["progress"] = true;
  sdFilter["is_active"] = true;
  sdFilter["file_size"] = true;
  sdFilter["layer"] = true;
  sdFilter["layer_count"] = true;
  sdFilter["last_error"] = true;
  statusFilter["display_status"] = true;
  statusFilter["webhooks"] = true;
  statusFilter["idle_timeout"]["state"] = true;
  statusFilter["gcode_macro START_PRINT"]["prepare"] = true;
  statusFilter["gcode_move"]["gcode_position"] = true;
  statusFilter["extruder"] = true;
  statusFilter["heater_bed"] = true;
  statusFilter["fan"]["speed"] = true;
  statusFilter["output_pin fan0"]["value"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) return false;
  http.end();
  const auto status = doc["result"]["status"].as<JsonObjectConst>();
  const auto print = status["print_stats"];
  const auto sd = status["virtual_sdcard"];
  const auto display = status["display_status"];
  const auto hooks = status["webhooks"];
  const char* klippy = hooks["state"] | "";
  if (!*klippy) return !finalRead && printerStatus(connection, out);
  if (strcmp(klippy, "ready") == 0 && !print["state"].is<const char*>())
    return !finalRead && printerStatus(connection, out);

  PrinterData result;
  result.ok = true;
  result.klippyReady = strcmp(klippy, "ready") == 0;
  const char* job = print["state"] | "unknown";
  strlcpy(result.state, result.klippyReady ? job : klippy, sizeof(result.state));
  const bool terminal = strcmp(job, "complete") == 0 || strcmp(job, "cancelled") == 0 ||
                        strcmp(job, "canceled") == 0 || strcmp(job, "error") == 0;
  const char* idle = status["idle_timeout"]["state"] | "";
  const bool busy = strcmp(idle, "Printing") == 0;
  const int prepare = status["gcode_macro START_PRINT"]["prepare"] | -1;
  const bool sdActive = sd["is_active"] | false;
  const char* vendorPhase = nullptr;
  const bool startingPrint = !strcmp(job, "printing") && (print["info"]["current_layer"] | (sd["layer"] | 0)) == 0;
  static uint32_t lastVendorAt = 0;
  static bool idleChecked = false, vendorHasPhase = false;
  static bool lastComplete = false;
  bool vendorSeen = !integrationConfig().printerTls && knownCrealityHost(false);
  bool vendorConfirmed = false;
  const bool complete = !strcmp(job, "complete");
  const bool stableIdle = result.klippyReady && (complete || !strcmp(job, "standby")) &&
                          !busy && !sdActive && prepare == 0;
  if (!stableIdle || complete != lastComplete) idleChecked = false;
  lastComplete = complete;
  const bool vendorDue = kind == PrinterRead::BeforePowerOff || !idleChecked || vendorHasPhase || crealityError || millis() - lastVendorAt >= 60000;
  if (!finalRead && vendorDue && result.klippyReady && !integrationConfig().printerTls &&
      ((kind == PrinterRead::BeforePowerOff && vendorSeen) || (prepare >= 0 && (crealityError || prepare > 0 || !strcmp(job, "complete") || !strcmp(job, "standby") || startingPrint)))) {
    const auto vendor = CrealitySnapshot().read(deviceConfig().printerHost);
    vendorConfirmed = vendor.valid && vendor.phaseKnown;
    if (vendor.valid) vendorSeen = knownCrealityHost(true);
    if (vendor.errorCode) crealityError = *vendor.errorCode;
    vendorPhase = vendor.phase;
    vendorHasPhase = vendorPhase != nullptr;
    idleChecked = stableIdle;
    lastVendorAt = millis();
  }
  const char* operation = result.klippyReady && !crealityError
      ? printerOperation(job, prepare, vendorPhase, busy, sdActive) : nullptr;
  if (operation) {
    result.completionPending = !strcmp(job, "complete");
    strlcpy(result.phase, operation, sizeof(result.phase));
    if (terminal || !strcmp(job, "standby")) strlcpy(result.state, operation, sizeof(result.state));
  }
  const bool vendorAllowsCut = kind != PrinterRead::BeforePowerOff || !vendorSeen ||
                               integrationConfig().printerTls || vendorConfirmed;
  result.powerOffSafe = vendorAllowsCut && !operation && printerConfirmedIdle(hooks["state"] | "", job, idle,
                                             sd["is_active"].is<bool>(), sd["is_active"] | false);
  result.jobActive = result.klippyReady &&
      !terminal && (strcmp(job, "printing") == 0 || strcmp(job, "paused") == 0 ||
                    (sd["is_active"] | false));
  const char* error = vendorError(sd["last_error"]);
  const bool printError = strcmp(job, "error") == 0;
  result.error = strcmp(klippy, "error") == 0 || strcmp(klippy, "shutdown") == 0 ||
                 printError || (result.klippyReady && crealityError) || ((result.jobActive || prepare > 0) && *error);
  const char* displayMessage = display["message"] | "";
  const char* printMessage = print["message"] | "";
  if (result.error && result.klippyReady) {
    result.phase[0] = 0;
    strlcpy(result.state, "error", sizeof(result.state));
    result.powerOffSafe = false;
  }
  const char* message = result.klippyReady
      ? (printError && *printMessage ? printMessage :
         result.error && *error ? error :
         !terminal && (result.jobActive || busy) ?
             (*printMessage ? printMessage : displayMessage) : "")
      : (hooks["state_message"] | "");
  if (result.klippyReady && crealityError && !(printError && *printMessage)) formatCrealityError(result);
  else copyMessage(result.message, sizeof(result.message), message);
  if (!result.klippyReady) {
    out = result;
    return true;
  }

  const char* filename = print["filename"] | "";
  if (filename[0]) strlcpy(result.filename, filename, sizeof(result.filename));
  result.totalDuration = positive(print["total_duration"]);
  result.printDuration = positive(print["print_duration"]);
  result.filamentUsedMm = print["filament_used"] | 0.0f;
  result.curLayer = print["info"]["current_layer"] | -1;
  result.totalLayer = print["info"]["total_layer"] | -1;
  if (result.curLayer < 0) result.curLayer = sd["layer"] | -1;
  if (result.totalLayer <= 0) result.totalLayer = sd["layer_count"] | -1;
  result.fileProgress = fraction(sd["progress"]);
  result.progress = fraction(display["progress"]);
  if (result.progress < 0) result.progress = result.fileProgress;
  result.fan = fraction(status["fan"]["speed"]);
  if (result.fan < 0) result.fan = fraction(status["output_pin fan0"]["value"]);
  result.z = status["gcode_move"]["gcode_position"][2] | -1.0f;

  const auto nozzle = status["extruder"];
  result.nozzle = nozzle["temperature"] | -999.0f;
  result.nozzleTarget = nozzle["target"] | -999.0f;
  result.nozzlePower = nozzle["power"] | 0.0f;
  const auto bed = status["heater_bed"];
  result.bed = bed["temperature"] | -999.0f;
  result.bedTarget = bed["target"] | -999.0f;
  result.bedPower = bed["power"] | 0.0f;

  if (!result.error && !operation && !terminal && strcmp(job, "paused") != 0 && (result.jobActive || busy) &&
      (wiping(displayMessage) || wiping(result.message))) {
    strlcpy(result.phase, "Wiping", sizeof(result.phase));
  } else if (!result.error && !operation && result.jobActive && strcmp(job, "printing") == 0 && result.curLayer == 0) {
    strlcpy(result.phase, "Preparing", sizeof(result.phase));
  } else if (!result.error && !operation && strcmp(job, "standby") == 0 && busy) {
    strlcpy(result.phase, "Busy", sizeof(result.phase));
  }
  if (*filename && (result.jobActive || terminal)) {
    file.path = filename;
    file.size = sd["file_size"] | 0U;
    file.eventTime = doc["result"]["eventtime"] | -1.0;
  }
  out = result;
  return true;
} catch (const std::bad_alloc&) {
  Serial.println("Printer poll skipped: low memory");
  return false;
}

int printerPost(const char* path) try {
  if (!path || (strcmp(path, "/printer/print/pause") &&
                strcmp(path, "/printer/print/resume") &&
                strcmp(path, "/printer/print/cancel"))) {
    return 0;
  }

  PrinterConnection connection;
  if (!connection.open(path)) return 0;
  return connection.http.POST("");
} catch (const std::bad_alloc&) {
  return 0;
}
