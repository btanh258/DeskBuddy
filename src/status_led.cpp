#include "status_led.h"

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
#include <Arduino.h>
#include <driver/gpio.h>

#include "device_config.h"

namespace {
// JC2432W328C front LED. Each channel lights when driven low.
constexpr uint8_t redPin = 4, greenPin = 16, bluePin = 17;
constexpr uint32_t blinkHalfPeriodMs = 500;
// Both active-low channels use the same 82 of 16384 ticks (~0.5%).
constexpr uint8_t pwmBits = 14;
constexpr uint32_t pwmHz = 1000, dimDuty = 82;
bool available = false;
bool blinking = false;
uint32_t blinkStartedAt = 0;

struct LedChannel {
  uint8_t pin;
  bool on;
  bool attached = false;

  void start() {
    attached = ledcAttach(pin, pwmHz, pwmBits);
    if (attached && ledcOutputInvert(pin, true) && ledcWrite(pin, on ? dimDuty : 0)) return;
    suspend();
  }

  void set(bool light) {
    if (light != on && attached) ledcWrite(pin, light ? dimDuty : 0);
    on = light;
  }

  void suspend() {
    if (attached) ledcDetach(pin);
    attached = false;
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
};
LedChannel green{greenPin, true}, blue{bluePin, false};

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
  green.start();
  blue.start();
}

void statusLedUpdate(bool popupOpen, bool sleepBlocked, uint32_t now) {
  if (!available) return;
  if (popupOpen && !blinking) blinkStartedAt = now;
  blinking = popupOpen;
  // Start with the dark half so a new popup is visible from steady green.
  const bool blueOn = sleepBlocked && !popupOpen;
  const bool greenOn = popupOpen ? (now - blinkStartedAt) % (2 * blinkHalfPeriodMs) >= blinkHalfPeriodMs
                                 : !blueOn;
  blue.set(blueOn);
  green.set(greenOn);
}

void statusLedSetSleeping(bool sleeping) {
  if (!available) return;
  if (sleeping) {
    green.suspend();
    blue.suspend();
    // v2.2.50 left GPIO4 at its reset bias. A weak sink gives the red
    // indicator its original glow; driving the active-low LED would be brighter.
    pinMode(redPin, INPUT_PULLDOWN);
    if (gpio_hold_en(GPIO_NUM_4) != ESP_OK)
      Serial.println("Could not retain red LED pull-down during deep sleep");
  } else {
    pinMode(redPin, OUTPUT);
    digitalWrite(redPin, HIGH);
    gpio_hold_dis(GPIO_NUM_4);
    green.start();
    blue.start();
  }
}
#endif
