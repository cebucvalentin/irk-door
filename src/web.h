#pragma once

// WiFi + the web app. Joins the phone's hotspot (from secrets.h); if that doesn't work within
// WIFI_CONNECT_TIMEOUT_MS it also opens its own "SmartDoor" access point as a fallback.
namespace web {

void begin();
void loop();
void printStatus();
// True when joined to the hotspot, i.e. there's internet (not on the door's own network).
bool onHotspot();

// Try joining the hotspot again now (e.g. it was off when the door booted).
void retryHotspot();
// While on its own network, look for the hotspot every WIFI_RETRY_INTERVAL_MS. Saved in flash.
void setAutoRetry(bool on);

}  // namespace web
