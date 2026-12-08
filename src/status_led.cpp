#include "status_led.h"

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
#include <Arduino.h>
#include <driver/gpio.h>

#include "device_config.h"

namespace {
// JC2432W328C front LED. Each channel lights when driven low.
constexpr uint8_t redPin = 4, greenPin = 16, bluePin = 17;
constexpr uint32_t blinkHalfPeriodMs = 500;
// The inverted output lights green for 41 of 16384 ticks (~0.25%).
constexpr uint8_t greenPwmBits = 14;
constexpr uint32_t greenPwmHz = 1000;
constexpr uint32_t greenDimDuty = 41, greenOffDuty = 0;
bool available = false;
bool greenPwm = false;
bool greenOn = true;
bool blinking = false;
uint32_t blinkStartedAt = 0;

void startGreenPwm() {
  greenPwm = ledcAttach(greenPin, greenPwmHz, greenPwmBits);
  if (greenPwm && ledcOutputInvert(greenPin, true) &&
      ledcWrite(greenPin, greenOn ? greenDimDuty : greenOffDuty)) return;
  if (greenPwm) ledcDetach(greenPin);
  greenPwm = false;
  pinMode(greenPin, OUTPUT);
  digitalWrite(greenPin, HIGH);
}
}

void statusLedBegin() {
  const auto& config = deviceConfig();
  const uint8_t pins[] = {redPin, greenPin, bluePin};
  for (auto pin : pins) {
    if (pin == config.backlightPin || pin == config.speakerPin) return;
  }
  for (auto pin : pins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  gpio_hold_dis(GPIO_NUM_4);
  available = true;
  startGreenPwm();
}

void statusLedUpdate(bool popupOpen, uint32_t now) {
  if (!available) return;
  if (popupOpen && !blinking) blinkStartedAt = now;
  blinking = popupOpen;
  // Start with the dark half so a new popup is visible from steady green.
  const bool on = !popupOpen || (now - blinkStartedAt) % (2 * blinkHalfPeriodMs) >= blinkHalfPeriodMs;
  if (on != greenOn) {
    greenOn = on;
    if (greenPwm) ledcWrite(greenPin, on ? greenDimDuty : greenOffDuty);
  }
}

void statusLedSetSleeping(bool sleeping) {
  if (!available) return;
  if (sleeping) {
    if (greenPwm) ledcDetach(greenPin);
    greenPwm = false;
    pinMode(greenPin, OUTPUT);
    digitalWrite(greenPin, HIGH);
    // v2.2.50 left GPIO4 at its reset bias. A weak sink gives the red
    // indicator its original glow; driving the active-low LED would be brighter.
    pinMode(redPin, INPUT_PULLDOWN);
    if (gpio_hold_en(GPIO_NUM_4) != ESP_OK)
      Serial.println("Could not retain red LED pull-down during deep sleep");
  } else {
    pinMode(redPin, OUTPUT);
    digitalWrite(redPin, HIGH);
    gpio_hold_dis(GPIO_NUM_4);
    startGreenPwm();
  }
}
#endif
