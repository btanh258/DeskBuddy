#include "local_preferences.h"
#include "data.h"
#include "night_sleep.h"
#include "aod.h"
#include "ui_language.h"
#include <Preferences.h>
#include <algorithm>
#include <cstring>
#include <cstdio>

void uiLoadAwakeSeconds(int seconds);
int uiAwakeSeconds();

namespace {
struct SessionCheckpoint {
  int32_t running, paused, sitting, water, move, eye, snoozeWater, snoozeMove, snoozeEye;
};

struct DoseCheckpoint {
  int64_t snooze;
  int32_t hour, minute, enabled, fired, dismissed, taken, nextMinute, reserved;
};

struct DoseCheckpointV2 {
  DoseCheckpoint daily;
  CarriedDose first;
};

static_assert(sizeof(CarriedDose) == 16 && sizeof(DoseCheckpointV2) == 56);

struct WaterCheckpoint {
  int32_t day, glasses, pending;
};

static_assert(sizeof(SessionCheckpoint) == 36 && sizeof(DoseCheckpoint) == 40 && sizeof(WaterCheckpoint) == 12);

class LocalPreferences {
 public:
  void load() {
    Preferences probe;
    const bool existingInstall = probe.begin("deskbuddy", true);
    if (existingInstall) probe.end();
    ready = state.begin("deskbuddy", false);
    if (!ready) return;
    savedForecastModel = state.getInt("forecast_model", static_cast<int>(ForecastModel::IconGlobal));
    forecastModel.store(parseForecastModel(savedForecastModel));
    // Older installs could keep Always without ever writing display_awake.
    awakeSeconds = state.getInt("display_awake", existingInstall ? 0 : 30);
    uiLoadAwakeSeconds(awakeSeconds);
    if (!existingInstall && !state.putInt("display_awake", awakeSeconds)) awakeSeconds = -1;
    savedAod.duration = state.getInt("aod_duration", 0);
    savedAod.brightness = state.getInt("aod_bright", 10);
    savedAod.content = state.getInt("aod_content", 15);
    aod::settings = savedAod;
    aod::settings.validate();
    savedBrightness = state.getInt("display_bright", DefaultDisplayBrightness);
    displayBrightness = constrain(savedBrightness, 10, 100);
    savedTheme = state.getInt("display_theme", 0);
    displayTheme = savedTheme == static_cast<int>(ThemeMode::Day) ? ThemeMode::Day :
                   savedTheme == static_cast<int>(ThemeMode::Night) ? ThemeMode::Night : ThemeMode::Auto;
    savedLanguage = state.getInt("ui_language", 0);
    uiLanguage = savedLanguage == static_cast<int>(UiLanguage::Vietnamese) ? UiLanguage::Vietnamese : UiLanguage::English;
    constexpr NightSleepSettings defaults;
    nightSleepSettings.enabled = state.getBool("sleep_on", defaults.enabled);
    nightSleepSettings.startMinute = constrain(state.getInt("sleep_from", defaults.startMinute), 0, 1439);
    nightSleepSettings.endMinute = constrain(state.getInt("sleep_until", defaults.endMinute), 0, 1439);
    savedSleepSettings = nightSleepSettings;

    for (int i = 0; i < 2; ++i) {
      auto& alarm = g_timer.alarms[i];
      alarm.hour = constrain(state.getInt(key("al", i, "h"), i == 0 ? 7 : 22), 0, 23);
      alarm.minute = constrain(state.getInt(key("al", i, "m"), 0), 0, 59);
      alarm.enabled = state.getBool(key("al", i, "en"), false);
      alarm.firedDay = state.getInt(key("al", i, "day"), -1);
      snprintf(alarm.label, sizeof(alarm.label), "Alarm %d", i + 1);
      alarms[i] = alarm;
    }

    g_work.running = state.getBool("wk_run", false);
    g_work.paused = g_work.running && state.getBool("wk_pause", false);
    g_work.sitSec = max<int32_t>(0, state.getInt("wk_sit", 0));
    g_work.sinceWater = max<int32_t>(0, state.getInt("wk_sw", 0));
    g_work.sinceMove = max<int32_t>(0, state.getInt("wk_sm", 0));
    g_work.sinceEye = max<int32_t>(0, state.getInt("wk_se", 0));
    SessionCheckpoint checkpoint;
    if (state.getBytesLength("work_v1") == sizeof(checkpoint) &&
        state.getBytes("work_v1", &checkpoint, sizeof(checkpoint)) == sizeof(checkpoint)) {
      g_work.running = checkpoint.running;
      g_work.paused = checkpoint.running && checkpoint.paused;
      g_work.sitSec = checkpoint.sitting;
      g_work.sinceWater = checkpoint.water;
      g_work.sinceMove = checkpoint.move;
      g_work.sinceEye = checkpoint.eye;
      g_work.snoozeWaterAt = checkpoint.snoozeWater;
      g_work.snoozeMoveAt = checkpoint.snoozeMove;
      g_work.snoozeEyeAt = checkpoint.snoozeEye;
    }
    savedSession = session();
    WaterCheckpoint water;
    if (state.getBytesLength("water_v1") != sizeof(water) ||
        state.getBytes("water_v1", &water, sizeof(water)) != sizeof(water)) {
      water = {state.getInt("wk_wyd", -1), state.getInt("wk_wtr", 0), 0};
    }
    g_work.waterYday = water.day;
    g_work.waterGlasses = std::clamp<int32_t>(water.glasses, 0, WORK_WATER_MAX);
    g_work.pendingWaterGlasses = std::clamp<int32_t>(water.pending, 0, WORK_WATER_MAX);
    savedWater = {g_work.waterYday, g_work.waterGlasses, g_work.pendingWaterGlasses};
    g_work.medCount = constrain(state.getInt("dose_count", state.getInt("wk_medn", 2)), 1, WORK_MED_MAX);
    // Only old firmware wrote these keys. New installs never inherit the
    // previous implicit enabled defaults just because the water log was used.
    bool legacyDoses = state.isKey("wk_medn") || state.isKey("wk_run") || state.isKey("wk_sit");
    for (int i = 0; i < WORK_MED_MAX && !legacyDoses; ++i) {
      for (const char* field : {"h", "m", "e", "f", "d", "t", "s"})
        legacyDoses |= state.isKey(key("md", i, field));
    }
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      auto& dose = g_work.meds[i];
      dose.hour = constrain(state.getInt(key("md", i, "h"), (8 + i * 6) % 24), 0, 23);
      dose.minute = constrain(state.getInt(key("md", i, "m"), 0), 0, 59);
      dose.enabled = state.getBool(key("md", i, "e"), legacyDoses && i < 2);
      dose.firedYday = state.getInt(key("md", i, "f"), -1);
      dose.dismissedDay = state.getInt(key("md", i, "d"), -1);
      dose.taken = state.getBool(key("md", i, "t"), false);
      dose.snoozeUntil = state.getLong64(key("md", i, "s"), 0);
      DoseCheckpoint stored;
      DoseCheckpointV2 full{};
      const char* name = key("dose", i, "v2");
      const auto length = state.getBytesLength(name);
      bool hasV2 = false;
      dose.carried.clear();
      if (length == sizeof(full)) {
        hasV2 = state.getBytes(name, &full, sizeof(full)) == sizeof(full);
      } else if (length > sizeof(full) && (length - sizeof(full)) % sizeof(CarriedDose) == 0) {
        std::vector<uint8_t> bytes(length);
        if (state.getBytes(name, bytes.data(), length) == length) {
          memcpy(&full, bytes.data(), sizeof(full));
          dose.carried.resize((length - sizeof(DoseCheckpoint)) / sizeof(CarriedDose));
          memcpy(dose.carried.data(), bytes.data() + sizeof(DoseCheckpoint), length - sizeof(DoseCheckpoint));
          hasV2 = true;
        }
      }
      if (hasV2) {
        stored = full.daily;
        if (full.first.until && dose.carried.empty()) dose.carried.push_back(full.first);
      }
      name = key("dose", i, "v1");
      if (hasV2 || (state.getBytesLength(name) == sizeof(stored) &&
                    state.getBytes(name, &stored, sizeof(stored)) == sizeof(stored))) {
        dose.hour = stored.hour;
        dose.minute = stored.minute;
        dose.enabled = stored.enabled;
        dose.firedYday = stored.fired;
        dose.dismissedDay = stored.dismissed;
        dose.taken = stored.taken;
        dose.nextMinute = stored.nextMinute;
        dose.snoozeUntil = stored.snooze;
      }
    }
    work = g_work;
  }

  void save(uint32_t now, bool checkpointWork) {
    if (!ready) return;
    saveInt("display_theme", static_cast<int>(displayTheme), savedTheme);
    saveInt("forecast_model", static_cast<int>(forecastModel.load()), savedForecastModel);
    saveInt("ui_language", static_cast<int>(uiLanguage.load()), savedLanguage);
    saveInt("display_awake", uiAwakeSeconds(), awakeSeconds);
    saveInt("aod_duration", aod::settings.duration, savedAod.duration);
    saveInt("aod_bright", aod::settings.brightness, savedAod.brightness);
    saveInt("aod_content", aod::settings.content, savedAod.content);
    saveInt("display_bright", displayBrightness, savedBrightness);
    saveBool("sleep_on", nightSleepSettings.enabled, savedSleepSettings.enabled);
    saveInt("sleep_from", nightSleepSettings.startMinute, savedSleepSettings.startMinute);
    saveInt("sleep_until", nightSleepSettings.endMinute, savedSleepSettings.endMinute);
    for (int i = 0; i < 2; ++i) {
      const auto& alarm = g_timer.alarms[i];
      auto& saved = alarms[i];
      saveInt(key("al", i, "h"), alarm.hour, saved.hour);
      saveInt(key("al", i, "m"), alarm.minute, saved.minute);
      saveBool(key("al", i, "en"), alarm.enabled, saved.enabled);
      saveInt(key("al", i, "day"), alarm.firedDay, saved.firedDay);
    }

    const auto current = session();
    const bool sessionChanged = savedSession.running != current.running || savedSession.paused != current.paused;
    if (checkpointWork || sessionChanged || now - lastWorkSave >= 30000) {
      lastWorkSave = now;
      if (memcmp(&savedSession, &current, sizeof(current)) != 0 &&
          state.putBytes("work_v1", &current, sizeof(current)) == sizeof(current)) savedSession = current;
    }
    const WaterCheckpoint water{g_work.waterYday, g_work.waterGlasses, g_work.pendingWaterGlasses};
    if (memcmp(&savedWater, &water, sizeof(water)) != 0 &&
        state.putBytes("water_v1", &water, sizeof(water)) == sizeof(water)) savedWater = water;
    saveInt("dose_count", g_work.medCount, work.medCount);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      const auto& dose = g_work.meds[i];
      auto& saved = work.meds[i];
      const auto currentDose = doseRecord(dose);
      const auto previousDose = doseRecord(saved);
      if (memcmp(&currentDose, &previousDose, sizeof(currentDose)) == 0 && dose.carried == saved.carried) continue;
      const auto name = key("dose", i, "v2");
      if (dose.carried.size() <= 1) {
        if (state.putBytes(name, &currentDose, sizeof(currentDose)) == sizeof(currentDose)) saved = dose;
      } else {
        // Commit today's state and all earlier snoozes in one NVS write.
        const auto extra = (dose.carried.size() - 1) * sizeof(CarriedDose);
        std::vector<uint8_t> bytes(sizeof(currentDose) + extra);
        memcpy(bytes.data(), &currentDose, sizeof(currentDose));
        memcpy(bytes.data() + sizeof(currentDose), dose.carried.data() + 1, extra);
        if (state.putBytes(name, bytes.data(), bytes.size()) == bytes.size()) saved = dose;
      }
    }
  }

 private:
  Preferences state;
  bool ready = false;
  char keyBuffer[12];
  int awakeSeconds = 0, savedTheme = 0, savedLanguage = 0;
  aod::Settings savedAod;
  int savedBrightness = DefaultDisplayBrightness;
  int savedForecastModel = static_cast<int>(ForecastModel::IconGlobal);
  TimerMgr::Alarm alarms[2];
  NightSleepSettings savedSleepSettings;
  WorkMgr work;
  WaterCheckpoint savedWater{};
  uint32_t lastWorkSave = 0;
  SessionCheckpoint savedSession{};

  static SessionCheckpoint session() {
    return {g_work.running, g_work.paused, static_cast<int32_t>(g_work.sitSec),
            static_cast<int32_t>(g_work.sinceWater), static_cast<int32_t>(g_work.sinceMove),
            static_cast<int32_t>(g_work.sinceEye), static_cast<int32_t>(g_work.snoozeWaterAt),
            static_cast<int32_t>(g_work.snoozeMoveAt), static_cast<int32_t>(g_work.snoozeEyeAt)};
  }

  static DoseCheckpointV2 doseRecord(const MedDose& dose) {
    return {{dose.snoozeUntil, dose.hour, dose.minute, dose.enabled, dose.firedYday, dose.dismissedDay, dose.taken, dose.nextMinute, 0},
            dose.carried.empty() ? CarriedDose{} : dose.carried.front()};
  }

  const char* key(const char* prefix, int slot, const char* field) {
    snprintf(keyBuffer, sizeof(keyBuffer), "%s%d%s", prefix, slot, field);
    return keyBuffer;
  }

  void saveInt(const char* name, int value, int& saved) {
    if (value != saved && state.putInt(name, value)) saved = value;
  }

  void saveBool(const char* name, bool value, bool& saved) {
    if (value != saved && state.putBool(name, value)) saved = value;
  }
};

LocalPreferences preferences;
}  // namespace

void loadUserState() { preferences.load(); }
void persistUserState(bool checkpointWork) { preferences.save(millis(), checkpointWork); }
