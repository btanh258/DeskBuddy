#pragma once

#include <cstring>

// Creality LAN reports the current operation separately from Moonraker's file state.
inline const char* crealityPrintPhase(int state, int step) {
  if (state != 1 && state != 9) return nullptr;
  switch (step) {
    case 1: return "Object detection";
    case 2: case 4: case 13: return "Homing";
    case 3: return "Wiping";
    case 5: return "Leveling";
    case 7: case 19: return "Loading filament";
    case 11: return "Heating nozzle";
    case 12: return "Heating bed";
    case 15: return "Print Plate Detection";
    case 16: return "Plate presence check";
    case 20: case 21: return "PA calibration";
    default: return nullptr;
  }
}

inline const char* printerOperation(const char* job, int prepare, const char* vendorPhase,
                                    bool busy, bool sdActive) {
  if (!std::strcmp(job, "paused") || !std::strcmp(job, "error")) return nullptr;
  if (vendorPhase) return vendorPhase;
  if (prepare == 1 || prepare == 2) return "Preparing";
  if (!std::strcmp(job, "complete") && (busy || sdActive)) return "Busy";
  return nullptr;
}
