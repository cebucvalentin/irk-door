#pragma once
#include <Arduino.h>

// Detects bonded phones by resolving their rotating BLE addresses with their IRKs.
namespace presence {

void begin(bool pairingMode);

// Median RSSI of the closest known phone over RSSI_WINDOW_MS, or INT16_MIN if none seen recently.
int  filteredRssi();
// Milliseconds since a packet from a known phone was last seen.
uint32_t msSinceSeen();

int  knownPhoneCount();
bool isPairing();
void startPairing();
void forgetAll();

void setLogging(bool on);
void logTick();   // call from loop(); prints RSSI periodically when logging is on

}  // namespace presence
