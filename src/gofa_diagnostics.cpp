#ifdef DESKBUDDY_GOFA
#include <cstdio>

// Keep the signed status and its hex equivalent on Serial without the full
// mbedTLS error message catalogue. No connection or validation paths change.
extern "C" void __wrap_mbedtls_strerror(int code, char* out, size_t size) {
  if (out && size) snprintf(out, size, "%s0x%04X", code < 0 ? "-" : "", code < 0 ? 0u - unsigned(code) : unsigned(code));
}
#endif
