#pragma once

#include <mutex>

// The printer and internet workers share the ESP32 heap during HTTPS requests.
inline std::mutex backgroundTlsMutex;
