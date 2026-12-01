#pragma once
#include <WiFi.h>

// ---------- Pins (ESP32-C3) ----------
// Avoid 2, 8, 9 (strapping) and 18, 19 (USB) for outputs.
constexpr int PIN_SERVO_LOCK  = 4;
constexpr int PIN_SERVO_DOOR  = 5;
constexpr int PIN_DOOR_SENSOR = 3;   // reed/limit switch to GND, LOW = door closed
constexpr int PIN_STATUS_LED  = 8;   // onboard RGB LED (WS2812) on most C3 dev boards
constexpr int PIN_PAIR_BUTTON = 9;   // BOOT button: press and hold right *after* reset = pairing mode

// 0-255. The LED is very bright at full power, and a low value draws less current.
constexpr uint8_t LED_BRIGHTNESS = 25;

// Set to false if you don't have a door sensor wired; closing is then purely timed.
constexpr bool USE_DOOR_SENSOR = false;

// ---------- Servo angles (tune to your mechanism) ----------
constexpr int LOCK_ANGLE_LOCKED   = 0;
constexpr int LOCK_ANGLE_UNLOCKED = 90;
constexpr int DOOR_ANGLE_CLOSED   = 0;
constexpr int DOOR_ANGLE_OPEN     = 100;

// Servos move with an eased motion (slow start, slow stop) instead of jumping: looks natural and
// keeps current spikes small, so they can run off the ESP32's 5V pin.
constexpr float    SERVO_SPEED_DEG_PER_S = 100;  // average speed: 90 deg takes ~0.9 s. Lower = slower.
constexpr uint32_t SERVO_FRAME_MS = 20;          // update once per 50 Hz servo frame
// Extra time after the move for the servo to physically catch up.
constexpr uint32_t SERVO_SETTLE_MS = 300;
// Stop the PWM signal once a servo is in position: no idle current, no jitter.
// The gears' friction still holds the position. Set false if your mechanism gets pushed back.
constexpr bool SERVO_DETACH_WHEN_IDLE = true;

// ---------- Proximity (calibrate with the `rssi` serial command) ----------
// Defaults only: change them at runtime with the `near` / `far` serial commands (saved on the board).
constexpr int      RSSI_NEAR_DBM   = -55;    // filtered RSSI above this = phone near
constexpr int      RSSI_FAR_DBM    = -60;    // filtered RSSI below this = phone far (hysteresis gap)
constexpr uint32_t RSSI_WINDOW_MS  = 2000;   // filtered RSSI = median of the readings in this window
constexpr uint32_t NEAR_DWELL_MS   = 500;   // must stay near this long before unlocking
constexpr uint32_t FAR_DWELL_MS    = 2000;   // must stay far this long before closing
constexpr uint32_t LOST_TIMEOUT_MS = 15000;  // no packets for this long = phone gone
constexpr uint32_t BLE_SCAN_WINDOW_MS = 60;  // of every 100 ms; the rest goes to WiFi

// Max time to wait for the door sensor to report closed before giving up on locking.
constexpr uint32_t CLOSE_TIMEOUT_MS = 5000;

constexpr const char* DEVICE_NAME = "SmartDoor";

// ---------- WiFi / web app ----------
// Hotspot name + password go in src/secrets.h (copy secrets.example.h).
constexpr const char* HOSTNAME = "smartdoor";  // http://smartdoor.local
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
// While on its own network, check this often whether the hotspot has appeared (if auto-retry is on).
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 30000;
// Many small ESP32-C3 boards (e.g. SuperMini) have a badly matched antenna and can't connect at full
// power. 8.5 dBm is the commonly used fix. Raise it (WIFI_POWER_11dBm, _15dBm...) if range is too short.
constexpr wifi_power_t WIFI_TX_POWER = WIFI_POWER_8_5dBm;
// Fallback network the ESP32 creates itself if the hotspot isn't reachable (password min. 8 chars).
constexpr const char* AP_SSID     = "SmartDoor";
constexpr const char* AP_PASSWORD = "smartdoor";

// ---------- Call to open (SIP) ----------
// Account (SIP_USER / SIP_PASSWORD) goes in src/secrets.h. Free accounts: subscribe.linphone.org
constexpr const char* SIP_DOMAIN = "sip.linphone.org";
constexpr bool     SIP_USE_TLS = true;       // TLS on 443: encrypted and rarely blocked. false = plain TCP 5060
constexpr uint16_t SIP_TLS_PORT = 443;
constexpr uint16_t SIP_TCP_PORT = 5060;
constexpr uint32_t SIP_EXPIRES_S = 600;      // registration lifetime we ask for (renewed at 80%)
constexpr uint32_t SIP_KEEPALIVE_MS = 25000; // keeps the mobile network from dropping the idle connection
constexpr uint32_t CALL_OPEN_MS = 15000;     // after an allowed call: stay open this long, then back to the previous mode
