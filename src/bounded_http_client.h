#pragma once

#include <Arduino.h>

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
    if (value < 0) delay(1);
    return value;
  }

  int read(uint8_t* buffer, size_t size) override {
    return expired() ? -1 : Client::read(buffer, size);
  }

  size_t readBytes(char* buffer, size_t size) override {
    return readBytes(reinterpret_cast<uint8_t*>(buffer), size);
  }

  size_t readBytes(uint8_t* buffer, size_t size) override {
    size_t used = 0;
    uint32_t lastByte = millis();
    while (used < size && !expired()) {
      const int count = Client::read(buffer + used, size - used);
      if (count > 0) {
        used += static_cast<size_t>(count);
        lastByte = millis();
        continue;
      }
      // TLS may return -1 between records on a live connection.
      if (!Client::connected() || millis() - lastByte >= this->getTimeout()) break;
      delay(1);
    }
    return used;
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
