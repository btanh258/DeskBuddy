#include "data.h"
#include "device_config.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <ctype.h>
#ifdef DESKBUDDY_WOKWI
#include <sys/time.h>
#include <time.h>
#endif

namespace {

bool openPrinter(HTTPClient& http, WiFiClient& client, const String& path) {
  http.useHTTP10(true);
  http.setConnectTimeout(1800);
  http.setTimeout(2500);
  const auto& config = deviceConfig();
  return http.begin(client, String("http://") + config.printerHost + ":" + String(config.printerPort) + path);
}

float positive(JsonVariantConst value) {
  const float result = value.is<float>() ? value.as<float>() : -1;
  return isfinite(result) && result >= 0 ? result : -1;
}

float fraction(JsonVariantConst value) {
  const float result = positive(value);
  return result <= 1 ? result : -1;
}

#ifdef DESKBUDDY_WOKWI
bool leap(int year) {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

void seedSimulatorClock(const String& date) {
  if (time(nullptr) >= 1700000000 || !date.length()) return;
  int day, year, hour, minute, second;
  char name[4], zone[4];
  if (sscanf(date.c_str(), "%*3s, %d %3s %d %d:%d:%d %3s",
             &day, name, &year, &hour, &minute, &second, zone) != 7 ||
      strcmp(zone, "GMT") != 0 || year < 2023 || year > 2099 ||
      day < 1 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
      second < 0 || second > 59) return;
  static constexpr const char* months[] =
      {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  static constexpr int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int month = 0;
  while (month < 12 && strcmp(months[month], name) != 0) ++month;
  if (month == 12 || day > lengths[month] + (month == 1 && leap(year))) return;
  time_t days = day - 1;
  for (int y = 1970; y < year; ++y) days += 365 + leap(y);
  for (int m = 0; m < month; ++m) days += lengths[m] + (m == 1 && leap(year));
  timeval timestamp{days * 86400 + hour * 3600 + minute * 60 + second, 0};
  settimeofday(&timestamp, nullptr);
}
#endif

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
  WiFiClient client;
  HTTPClient http;
  const String path = String("/server/files/metadata?filename=") + encodePath(filename, false);
  if (!openPrinter(http, client, path) || http.GET() != HTTP_CODE_OK) return false;
  JsonDocument filter;
  filter["result"]["filament_weight_total"] = true;
  filter["result"]["estimated_time"] = true;
  filter["result"]["layer_count"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) return false;
  const auto result = doc["result"];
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
  WiFiClient client;
  HTTPClient http;
  const String path = String("/server/files/gcodes/") + encodePath(filename, true);
  if (!openPrinter(http, client, path)) return false;
  http.addHeader("Range", "bytes=-65536");
  if (http.GET() != 206) return false;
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

bool printerStatus(PrinterData& out) {
  WiFiClient client;
  HTTPClient http;
  if (!openPrinter(http, client, "/printer/info") || http.GET() != HTTP_CODE_OK) return false;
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
  out.updatedMs = millis();
  out.ok = true;
  return true;
}

}  // namespace

void fetchPrinterMetadata(const String& path, PrinterData& out, PrinterMetadataStep step) {
  Metadata meta{out.modelGrams, out.estTime, out.totalLayer};
  if (step == PrinterMetadataStep::Lookup) {
    Metadata info;
    if (readMetadata(path.c_str(), info)) {
      if (info.grams >= 0) meta.grams = info.grams;
      if (info.seconds > 0) meta.seconds = info.seconds;
      if (info.layers > 0) meta.layers = info.layers;
    }
  } else {
    readGcodeTail(path.c_str(), meta);
  }
  out.modelGrams = meta.grams;
  out.estTime = meta.seconds;
  out.totalLayer = meta.layers;
}

bool fetchActiveJobId(const String& path, PrinterJobId& out) {
  WiFiClient client;
  HTTPClient http;
  if (!openPrinter(http, client, "/server/history/list?limit=1&order=desc") ||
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
  if (!*id || strlen(id) >= sizeof(out.id) || !isfinite(start) || start <= 0 ||
      path != (job["filename"] | "") || strcmp(job["status"] | "", "in_progress") != 0)
    return false;
  strlcpy(out.id, id, sizeof(out.id));
  out.start = start;
  return true;
}

bool fetchPrinter(PrinterData& out, PrinterFile& file) {
  file = {};
  static constexpr char path[] =
      "/printer/objects/query?print_stats&virtual_sdcard&display_status&webhooks"
      "&idle_timeout&gcode_move&extruder&heater_bed&fan&output_pin%20fan0";
  WiFiClient client;
  HTTPClient http;
  if (!openPrinter(http, client, path)) return false;
#ifdef DESKBUDDY_WOKWI
  const char* headers[] = {"Date"};
  http.collectHeaders(headers, 1);
#endif
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    return code > 0 && printerStatus(out);
  }
#ifdef DESKBUDDY_WOKWI
  seedSimulatorClock(http.header("Date"));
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
  const char* klippy = hooks["state"] | "ready";
  if (strcmp(klippy, "ready") == 0 && !print["state"].is<const char*>())
    return printerStatus(out);

  PrinterData result;
  result.updatedMs = millis();
  result.ok = true;
  result.klippyReady = strcmp(klippy, "ready") == 0;
  const char* job = print["state"] | "unknown";
  strlcpy(result.state, result.klippyReady ? job : klippy, sizeof(result.state));
  const bool terminal = strcmp(job, "complete") == 0 || strcmp(job, "cancelled") == 0 ||
                        strcmp(job, "canceled") == 0 || strcmp(job, "error") == 0;
  const bool busy = strcmp(status["idle_timeout"]["state"] | "", "Printing") == 0;
  result.jobActive = result.klippyReady &&
      !terminal && (strcmp(job, "printing") == 0 || strcmp(job, "paused") == 0 ||
                    (sd["is_active"] | false));
  const char* error = vendorError(sd["last_error"]);
  const bool printError = strcmp(job, "error") == 0;
  result.error = strcmp(klippy, "error") == 0 || strcmp(klippy, "shutdown") == 0 ||
                 printError || (result.jobActive && *error);
  const char* displayMessage = display["message"] | "";
  const char* printMessage = print["message"] | "";
  const char* message = result.klippyReady
      ? (printError && *printMessage ? printMessage :
         result.error && *error ? error :
         !terminal && (result.jobActive || busy) ?
             (*printMessage ? printMessage : displayMessage) : "")
      : (hooks["state_message"] | "");
  copyMessage(result.message, sizeof(result.message), message);
  if (!result.klippyReady) {
    out = result;
    return true;
  }

  const char* filename = print["filename"] | "";
  if (filename[0]) strlcpy(result.filename, filename, sizeof(result.filename));
  result.totalDuration = print["total_duration"] | 0.0f;
  result.printDuration = print["print_duration"] | 0.0f;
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

  if (!terminal && strcmp(job, "paused") != 0 && (result.jobActive || busy) &&
      (wiping(displayMessage) || wiping(result.message))) {
    strlcpy(result.phase, "Wiping", sizeof(result.phase));
  } else if (result.jobActive && strcmp(job, "printing") == 0 && result.curLayer == 0) {
    strlcpy(result.phase, "Preparing", sizeof(result.phase));
  } else if (strcmp(job, "standby") == 0 && busy) {
    strlcpy(result.phase, "Busy", sizeof(result.phase));
  }
  if (*filename && result.jobActive) {
    file.path = filename;
    file.size = sd["file_size"] | 0U;
    file.eventTime = doc["result"]["eventtime"] | -1.0;
  }
  out = result;
  return true;
}

bool printerPost(const char* path) {
  if (!path || (strcmp(path, "/printer/print/pause") &&
                strcmp(path, "/printer/print/resume") &&
                strcmp(path, "/printer/print/cancel"))) {
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  if (!openPrinter(http, client, path)) return false;
  const int status = http.POST("");
  return status >= 200 && status < 300;
}
