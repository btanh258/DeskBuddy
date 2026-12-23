#include "data.h"
#include "background_tls.h"
#include "bounded_http_client.h"
#include "device_config.h"
#include "sim_clock.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace {

struct Condition {
  int first;
  int last;
  const char* name;
  const char* icon;
};

constexpr Condition conditions[] = {
    {0, 0, "Clear sky", "SUN"},
    {1, 1, "Mostly clear", "SUN"},
    {2, 2, "Partly cloudy", "SUN/CLD"},
    {3, 3, "Overcast", "CLD"},
    {45, 48, "Fog", "FOG"},
    {51, 57, "Drizzle", "RAIN"},
    {61, 67, "Rain", "RAIN"},
    {71, 77, "Snow", "SNOW"},
    {80, 82, "Showers", "RAIN"},
    {85, 86, "Snow showers", "SNOW"},
    {95, 95, "Thunderstorm", "STORM"},
    {96, 99, "Storm + hail", "STORM"},
};

const Condition& conditionFor(int code) {
  for (const auto& condition : conditions) {
    if (code >= condition.first && code <= condition.last) return condition;
  }
  static constexpr Condition unknown{0, 0, "Unknown", "CLD"};
  return unknown;
}

String weatherCoordinates() {
  const auto& config = deviceConfig();
  return String("latitude=") + String(config.weatherLat, 3) +
         "&longitude=" + String(config.weatherLon, 3);
}

String forecastTimezone() {
  String encoded;
  for (const char* ch = integrationConfig().weatherTimezone; *ch; ++ch) {
    if (*ch == '/') encoded += "%2F";
    else if (*ch == '+') encoded += "%2B";
    else if ((*ch >= 'A' && *ch <= 'Z') || (*ch >= 'a' && *ch <= 'z') ||
             (*ch >= '0' && *ch <= '9') || *ch == '_' || *ch == '-') encoded += *ch;
    else return "auto";
  }
  return encoded.length() ? encoded : String("auto");
}

// Open-Meteo returns some numbers without a decimal point (e.g. 25, 0).
// ArduinoJson reports those as int, not float, so a strict is<float>()
// check rejects a perfectly good forecast and the whole page stays
// "Weather offline". Accept either representation everywhere below.
bool isNumber(JsonVariantConst value) { return value.is<float>() || value.is<int>(); }

bool getWeatherJson(String url, JsonDocument& doc, ClimateReport& report, bool forecast) try {
  // This is the HTTP worker, independent of the UI. An in-flight printer
  // request should not count as a failed weather/AQI sample.
  const std::lock_guard<std::mutex> lock(backgroundTlsMutex);
  BoundedHttpClient<WiFiClientSecure> client;
#ifdef DESKBUDDY_WOKWI
  // Allow the simulated weather connection to obtain a date even while its clock is unset.
  client.setInsecure();
#else
  client.useBuiltinCACertBundle();
#endif
  client.setHandshakeTimeout(15);
  HTTPClient http;
  http.useHTTP10(true);
  if (!http.begin(client, url)) {
    report.http = -100;
    return false;
  }
  url = String();  // HTTPClient now owns the host and path.
  http.setConnectTimeout(10000);
  http.setTimeout(8000);
#ifdef DESKBUDDY_WOKWI
  if (!clockReady()) {
    const char* headers[] = {"Date"};
    http.collectHeaders(headers, 1);
  }
#endif
  report.heap = ESP.getFreeHeap();
  report.block = ESP.getMaxAllocHeap();
  client.startRequest(25000);
  const int code = report.http = http.GET();
#ifdef DESKBUDDY_WOKWI
  if (code > 0) seedSimulatorClock(http.header("Date").c_str());
#endif
  if (code != HTTP_CODE_OK) {
    char detail[72]{};
    const int tls = report.tls = client.lastError(detail, sizeof(detail));
    Serial.printf("Climate HTTP=%d TLS=%d %s heap=%u largest=%u\n", code, tls, detail,
                  static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return false;
  }
  // Allocate the filter only after the TLS handshake has released its scratch space.
  JsonDocument filter;
  if (forecast) {
    filter["current"] = true;
    filter["hourly"]["time"] = true;
    filter["hourly"]["temperature_2m"] = true;
    filter["hourly"]["precipitation"] = true;
    filter["daily"] = true;
    filter["utc_offset_seconds"] = true;
  } else {
    filter["current"]["us_aqi"] = true;
    filter["current"]["pm2_5"] = true;
  }
  if (filter.overflowed()) {
    report.json = -1;
    return false;
  }
  const auto err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  report.json = static_cast<int>(err.code());
  if (err) Serial.printf("Climate JSON=%s heap=%u\n", err.c_str(), static_cast<unsigned>(ESP.getFreeHeap()));
  return !err;
} catch (const std::bad_alloc&) {
  report.json = -2;
  Serial.println("Climate low heap");
  return false;
}

bool readForecast(JsonDocument& doc, ForecastModel model, ClimateReport& report) {
  const char* modelId = model == ForecastModel::Auto ? "best_match" :
                        model == ForecastModel::GfsGlobal ? "gfs_global" : "icon_global";
  return getWeatherJson(
      String("https://api.open-meteo.com/v1/forecast?models=") + modelId + "&" + weatherCoordinates() +
          "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
          "precipitation_probability,weather_code,wind_speed_10m"
          "&hourly=temperature_2m,precipitation"
          "&daily=weather_code,temperature_2m_max,temperature_2m_min"
          "&timezone=" + forecastTimezone() + "&forecast_days=7&forecast_hours=25",
      doc, report, true);
}

int hourAt(const char* timestamp) {
  if (!timestamp || strlen(timestamp) < 16 || timestamp[10] != 'T') return -1;
  if (timestamp[11] < '0' || timestamp[11] > '9' || timestamp[12] < '0' || timestamp[12] > '9') return -1;
  const int hour = (timestamp[11] - '0') * 10 + timestamp[12] - '0';
  return hour >= 0 && hour < 24 ? hour : -1;
}

void fillHourly(JsonObjectConst hourly, const char* currentTime, WeatherData& result) {
  if (hourAt(currentTime) < 0) return;

  auto times = hourly["time"].as<JsonArrayConst>();
  size_t start = 0;
  for (JsonVariantConst stamp : times) {
    const char* text = stamp.as<const char*>();
    if (text && strncmp(text, currentTime, 13) == 0) break;
    ++start;
  }

  constexpr size_t hoursPerBin = 3;
  constexpr size_t sampleCount = sizeof(result.hourlyHour) / sizeof(result.hourlyHour[0]);
  for (size_t i = 0; i < sampleCount; ++i) {
    const size_t index = start + i * hoursPerBin;
    if (index >= times.size()) break;
    const int hour = hourAt(times[index].as<const char*>());
    if (hour < 0) continue;
    result.hourlyHour[i] = hour;
    const auto temp = hourly["temperature_2m"][index];
    if (isNumber(temp)) result.hourlyTemp[i] = temp.as<float>();

    // Open-Meteo timestamps precipitation at the end of its accumulation hour.
    // For a bin starting at 18:00, add the amounts at 19:00, 20:00 and 21:00.
    float precipitationTotal = 0;
    for (size_t offset = 1; offset <= hoursPerBin; ++offset) {
      const size_t next = index + offset;
      const auto precipitation = hourly["precipitation"][next];
      if (!isNumber(precipitation) ||
          hourAt(times[next].as<const char*>()) != (hour + static_cast<int>(offset)) % 24) {
        precipitationTotal = NAN;
        break;
      }
      precipitationTotal += precipitation.as<float>();
    }
    result.hourlyPrecipMm[i] = precipitationTotal;
  }
}

void fillDaily(JsonObjectConst daily, WeatherData& result) {
  static constexpr const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  constexpr size_t dayCount = sizeof(result.dailyDay) / sizeof(result.dailyDay[0]);
  for (size_t i = 0; i < dayCount; ++i) {
    const char* date = daily["time"][i] | "";
    int year, month, day;
    auto code = daily["weather_code"][i];
    auto high = daily["temperature_2m_max"][i];
    auto low = daily["temperature_2m_min"][i];
    if (sscanf(date, "%4d-%2d-%2d", &year, &month, &day) != 3) continue;

    struct tm calendar{};
    calendar.tm_year = year - 1900;
    calendar.tm_mon = month - 1;
    calendar.tm_mday = day;
    calendar.tm_hour = 12;
    calendar.tm_isdst = -1;
    if (mktime(&calendar) == (time_t)-1) continue;

    result.dailyDate[i] = forecastDate(calendar);
    strlcpy(result.dailyDay[i], days[calendar.tm_wday], sizeof(result.dailyDay[i]));
    if (code.is<int>()) result.dailyCode[i] = code.as<int>();
    result.dailyMax[i] = isNumber(high) ? high.as<float>() : NAN;
    result.dailyMin[i] = isNumber(low) ? low.as<float>() : NAN;
  }
}

const char* airQualityLabel(int aqi) {
  if (aqi < 0) return "--";
  if (aqi <= 50) return "Good";
  if (aqi <= 100) return "Moderate";
  if (aqi <= 150) return "Sensitive";
  if (aqi <= 200) return "Unhealthy";
  if (aqi <= 300) return "Very unhealthy";
  return "Hazardous";
}

}  // namespace

const char* wmoText(int code) { return conditionFor(code).name; }
const char* wmoIcon(int code) { return conditionFor(code).icon; }

void setWeatherLocation(WeatherData& out) {
  const auto& location = deviceConfig().weatherLocation;
  static_assert(sizeof(out.location) >= sizeof(location), "Preserve complete UTF-8 location labels");
  const bool legacyDefault = strcmp(location, "Tan Phu, Dong Nai") == 0;
  strlcpy(out.location, legacyDefault ? "Tân Phú, Đồng Nai" : location, sizeof(out.location));
}

bool fetchWeather(WeatherData& out, ClimateReport& report) {
  JsonDocument doc;
  out.model = forecastModel.load();
  if (!readForecast(doc, out.model, report)) return false;
  auto current = doc["current"].as<JsonObjectConst>();
  if (!isNumber(current["temperature_2m"]) || !current["weather_code"].is<int>()) {
    return false;
  }

  WeatherData result;
  result.model = out.model;
  result.utcOffsetSeconds = doc["utc_offset_seconds"] | 0;
  fillHourly(doc["hourly"].as<JsonObjectConst>(), current["time"] | "", result);
  fillDaily(doc["daily"].as<JsonObjectConst>(), result);
  result.temp = current["temperature_2m"].as<float>();
  result.feels = current["apparent_temperature"] | static_cast<float>(NAN);
  result.humidity = current["relative_humidity_2m"] | static_cast<float>(NAN);
  result.precipProb = current["precipitation_probability"] | static_cast<float>(NAN);
  result.wind = current["wind_speed_10m"] | static_cast<float>(NAN);
  result.code = current["weather_code"].as<int>();
  result.aqiUpdatedMs = out.aqiUpdatedMs;
  result.aqi = out.aqi;
  result.pm25 = out.pm25;
  strlcpy(result.aqiText, out.aqiText, sizeof(result.aqiText));
  strlcpy(result.cond, wmoText(result.code), sizeof(result.cond));
  setWeatherLocation(result);
  result.updatedMs = millis();
  result.ok = true;
  out = result;
  return true;
}

bool fetchAirQuality(WeatherData& out, ClimateReport& report) {
  JsonDocument doc;
  if (!getWeatherJson(
          String("https://air-quality-api.open-meteo.com/v1/air-quality?") +
              weatherCoordinates() + "&current=us_aqi,pm2_5",
          doc, report, false) ||
      !isNumber(doc["current"]["us_aqi"])) {
    return false;
  }

  out.aqi = doc["current"]["us_aqi"].as<int>();
  out.aqiUpdatedMs = millis();
  out.pm25 = doc["current"]["pm2_5"] | static_cast<float>(NAN);
  strlcpy(out.aqiText, airQualityLabel(out.aqi), sizeof(out.aqiText));
  return true;
}
