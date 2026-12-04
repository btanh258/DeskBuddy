#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

template<typename Client>
class BoundedHttpClient : public Client {
 public:
  void startRequest(uint32_t timeout) {
    startedAt = millis();
    timeoutMs = timeout;
    timedOut = false;
  }

  int available() override { return expired() ? 0 : Client::available(); }
  uint8_t connected() override { return expired() ? 0 : Client::connected(); }

  int read() override {
    if (expired()) return -1;
    const int value = Client::read();
    if (value < 0) vTaskDelay(1);
    return value;
  }

  int read(uint8_t* buffer, size_t size) override {
    return expired() ? -1 : Client::read(buffer, size);
  }

 private:
  uint32_t startedAt = 0, timeoutMs = 0;
  bool timedOut = false;

  bool expired() {
    if (!timedOut && timeoutMs && millis() - startedAt >= timeoutMs) {
      timedOut = true;
      Client::stop();
      // Let an in-progress Stream read exit after closing the transport.
      Client::setTimeout(1);
    }
    return timedOut;
  }
};
