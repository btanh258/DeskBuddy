#include "night_sleep.h"

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_attr.h>
#include <esp_sleep.h>
#include <esp_wifi.h>

#include "data.h"
#include "device_config.h"
#include "status_led.h"

namespace {
constexpr gpio_num_t wakeButton = GPIO_NUM_0;
RTC_DATA_ATTR NightSleepPlan savedSleep{};
RTC_DATA_ATTR unsigned long savedStopwatchMs = 0;
RTC_DATA_ATTR long savedCountdownLeft = 0, savedCountdownTotal = 0;
RTC_DATA_ATTR bool savedCountdownPaused = false;
NightSleepPlan previousSleep;

void sleep(const NightSleepPlan& plan) {
  const auto backlight = static_cast<gpio_num_t>(deviceConfig().backlightPin);
  const time_t now = time(nullptr);
  if (backlight == wakeButton) {
    Serial.println("Deep sleep deferred: backlight shares the BOOT pin");
    return;
  }
  if (digitalRead(wakeButton) == LOW) {
    Serial.println("Deep sleep deferred: BOOT pin is low");
    return;
  }
  const bool timerWake = plan.mode == NightSleepMode::Test || plan.wakeAt != 0;
  const time_t seconds = plan.mode == NightSleepMode::Test ? nightSleepTestSeconds : plan.wakeAt - now;
  if (plan.mode == NightSleepMode::None || (timerWake && seconds <= 0)) return;

  auto result = esp_sleep_enable_ext0_wakeup(wakeButton, LOW);
  if (result == ESP_OK) result = rtc_gpio_pullup_en(wakeButton);
  if (result == ESP_OK && timerWake)
    result = esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(seconds) * 1000000);
  if (result == ESP_OK) result = gpio_hold_en(backlight);
  if (result == ESP_OK) {
    statusLedSetSleeping(true);
    gpio_deep_sleep_hold_en();
    savedSleep = plan;
    if (plan.mode == NightSleepMode::Test)
      Serial.printf("Deep sleep test, wake after %lld s or BOOT\n", static_cast<long long>(seconds));
    else if (timerWake) Serial.printf("Deep sleep, wake epoch=%lld or BOOT\n", static_cast<long long>(plan.wakeAt));
    else Serial.println("Manual deep sleep, wake with BOOT");
    Serial.flush();
    const bool wifiStopped = esp_wifi_stop() == ESP_OK;
    result = esp_deep_sleep_try_to_start();
    if (wifiStopped) esp_wifi_start();
    savedSleep = {};
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(backlight);
    statusLedSetSleeping(false);
  }
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  rtc_gpio_deinit(wakeButton);
  pinMode(wakeButton, INPUT_PULLUP);
  Serial.printf("Deep sleep not entered: %s\n", esp_err_to_name(result));
}
}  // namespace

bool restoreNightSleep(bool& testWake) {
  const auto cause = esp_sleep_get_wakeup_cause();
  if (cause != ESP_SLEEP_WAKEUP_UNDEFINED) rtc_gpio_deinit(wakeButton);
  pinMode(wakeButton, INPUT_PULLUP);
  statusLedBegin();
  if (cause == ESP_SLEEP_WAKEUP_UNDEFINED) return false;

  const auto backlight = static_cast<gpio_num_t>(deviceConfig().backlightPin);
  pinMode(backlight, OUTPUT);
  digitalWrite(backlight, LOW);
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis(backlight);

  previousSleep = savedSleep;
  savedSleep = {};
  testWake = previousSleep.mode == NightSleepMode::Test;
  if (previousSleep.mode != NightSleepMode::None) {
    g_timer.swAccumMs = savedStopwatchMs;
    g_timer.cdLeftSec = savedCountdownLeft;
    g_timer.cdTotalSec = savedCountdownTotal;
    g_timer.cdPaused = savedCountdownPaused;
  }
  // Only a timer wake before an alarm may skip the normal inactivity period.
  if (cause != ESP_SLEEP_WAKEUP_TIMER) previousSleep = {};
  return true;
}

bool wokeOnSchedule() {
  return previousSleep.mode == NightSleepMode::Scheduled || previousSleep.mode == NightSleepMode::Manual;
}

bool wokeBeforeReminder() { return wokeOnSchedule() && previousSleep.beforeReminder; }

bool resumingSleepAfterAlarm(time_t now) { return inAlarmWakeWindow(now, previousSleep); }

void enterNightSleep(const NightSleepPlan& plan) {
  savedStopwatchMs = g_timer.swAccumMs;
  savedCountdownLeft = g_timer.cdLeftSec;
  savedCountdownTotal = g_timer.cdTotalSec;
  savedCountdownPaused = g_timer.cdPaused;
  sleep(plan);
}
#endif
