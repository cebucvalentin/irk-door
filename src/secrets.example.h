#pragma once

// Copy this file to secrets.h and fill in your phone's hotspot.
// The ESP32-C3 only supports 2.4 GHz WiFi. On an iPhone, turn on
// Settings > Personal Hotspot > Maximize Compatibility.
// The SSID is your iPhone's name, exactly as shown (Settings > General > About > Name).
#define WIFI_SSID     "My iPhone"
#define WIFI_PASSWORD "hotspot-password"

// Call to open (optional): the door's own SIP account, e.g. from subscribe.linphone.org.
// Use a separate account from the one on your phone. Leave out to disable.
#define SIP_USER     "smartdoor"
#define SIP_PASSWORD "sip-account-password"
