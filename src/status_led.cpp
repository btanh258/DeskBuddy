#include "status_led.h"

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
#include <Arduino.h>

#include "device_config.h"

namespace {
// JC2432W328C front LED. Each channel lights when driven low.
constexpr uint8_t redPin = 4, greenPin = 16, bluePin = 17;
constexpr uint32_t blinkHalfPeriodMs = 500;
bool available = false;
bool greenOn = true;
bool blinking = false;
uint32_t blinkStartedAt = 0;
}

void statusLedBegin() {
  const auto& config = deviceConfig();
  const uint8_t pins[] = {redPin, greenPin, bluePin};
  for (auto pin : pins) {
    if (pin == config.backlightPin || pin == config.speakerPin) return;
  }
  for (auto pin : pins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, pin == greenPin ? LOW : HIGH);
  }
  available = true;
}

void statusLedUpdate(bool popupOpen, uint32_t now) {
  if (!available) return;
  if (popupOpen && !blinking) blinkStartedAt = now;
  blinking = popupOpen;
  // Start with the dark half so a new popup is visible from steady green.
  const bool on = !popupOpen || (now - blinkStartedAt) % (2 * blinkHalfPeriodMs) >= blinkHalfPeriodMs;
  if (on != greenOn) {
    greenOn = on;
    digitalWrite(greenPin, on ? LOW : HIGH);
  }
}

void statusLedSetSleeping(bool sleeping) {
  if (!available) return;
  if (sleeping) {
    digitalWrite(greenPin, HIGH);
    digitalWrite(bluePin, LOW);
  } else {
    digitalWrite(bluePin, HIGH);
    digitalWrite(greenPin, greenOn ? LOW : HIGH);
  }
}
#endif
