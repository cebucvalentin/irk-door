#include <Arduino.h>
#include <Preferences.h>

#include "console.h"
#include "app.h"
#include "config.h"
#include "door.h"
#include "presence.h"
#include "sip.h"
#include "web.h"

using app::Mode;
Mode mode = Mode::Auto;

bool phoneNear = false;
uint32_t nearSince = 0, farSince = 0;

// Thresholds, adjustable over serial/web and saved in flash so they survive reboots.
Preferences prefs;
int nearDbm = RSSI_NEAR_DBM;
int farDbm = RSSI_FAR_DBM;

namespace app {

// Set while the door is held open after a call; the mode to return to afterwards.
uint32_t callOpenUntilMs = 0;
Mode modeBeforeCall = Mode::Auto;

void setMode(Mode m) {
    door::resume();  // leave servo test mode, if active
    ::mode = m;
    callOpenUntilMs = 0;  // a manual choice cancels the "open for a call" timer
}

void openForCall() {
    Mode previous = callOpenUntilMs ? modeBeforeCall : ::mode;  // repeated calls extend the time
    setMode(Mode::ForceOpen);
    modeBeforeCall = previous;
    callOpenUntilMs = millis() + CALL_OPEN_MS;
    if (!callOpenUntilMs) callOpenUntilMs = 1;
}

void checkCallTimer() {
    if (!callOpenUntilMs || (int32_t)(millis() - callOpenUntilMs) < 0) return;
    console.printf("[call] open time over, back to %s\n", modeName(modeBeforeCall));
    setMode(modeBeforeCall);
}

Mode mode() { return ::mode; }

const char* modeName(Mode m) {
    switch (m) {
    case Mode::Auto:        return "auto";
    case Mode::ForceOpen:   return "force open";
    case Mode::ForceClosed: return "force closed";
    }
    return "?";
}

bool phoneNear() { return ::phoneNear; }
int nearDbm() { return ::nearDbm; }
int farDbm() { return ::farDbm; }

bool setThresholds(int nearValue, int farValue) {
    if (nearValue <= farValue) {
        console.printf("near (%d) must be higher than far (%d), e.g. near -55, far -70\n", nearValue, farValue);
        return false;
    }
    ::nearDbm = nearValue;
    ::farDbm = farValue;
    prefs.putInt("near", nearValue);
    prefs.putInt("far", farValue);
    console.printf("thresholds: near > %d dBm, far < %d dBm (saved)\n", nearValue, farValue);
    return true;
}

}  // namespace app

// Turns noisy RSSI into a stable near/far decision using two thresholds plus dwell times.
void updateProximity() {
    uint32_t now = millis();
    int rssi = presence::filteredRssi();
    bool lost = presence::msSinceSeen() > LOST_TIMEOUT_MS;
    bool looksNear = !lost && rssi > nearDbm;
    bool looksFar = lost || rssi < farDbm;

    if (!looksNear) nearSince = now;
    if (!looksFar) farSince = now;

    if (!phoneNear && now - nearSince >= NEAR_DWELL_MS) {
        phoneNear = true;
        console.printf("[prox] phone NEAR (%d dBm)\n", rssi);
    } else if (phoneNear && now - farSince >= FAR_DWELL_MS) {
        phoneNear = false;
        console.println(lost ? "[prox] phone GONE (no signal)" : "[prox] phone FAR");
    }
}

// Writes the onboard RGB LED, only when the color actually changes.
void setLed(uint8_t r, uint8_t g, uint8_t b) {
    static uint32_t last = UINT32_MAX;
    uint32_t color = (r << 16) | (g << 8) | b;
    if (color == last) return;
    last = color;
    neopixelWrite(PIN_STATUS_LED, r * LED_BRIGHTNESS / 255, g * LED_BRIGHTNESS / 255,
                  b * LED_BRIGHTNESS / 255);
}

// blue blinking = pairing, purple = manual servo test, yellow = moving, green = open, red = locked
void updateStatusLed() {
    using door::State;
    State s = door::state();
    if (presence::isPairing()) {
        bool on = millis() / 500 % 2;
        setLed(0, 0, on ? 255 : 0);
    } else if (door::isManual()) {
        setLed(160, 0, 255);
    } else if (s == State::Locked) {
        setLed(255, 0, 0);
    } else if (s == State::Open) {
        setLed(0, 255, 0);
    } else {
        setLed(255, 150, 0);
    }
}

void printHelp() {
    console.println(
        "commands:\n"
        "  lock <angle>  move the lock servo to 0-180 deg (testing, pauses automation)\n"
        "  door <angle>  move the door servo to 0-180 deg (testing, pauses automation)\n"
        "  open    run the unlock + open sequence, stay open\n"
        "  close   run the close + lock sequence, stay closed\n"
        "  auto    go back to phone-controlled mode\n"
        "  status  show state and servo angles\n"
        "  rssi    toggle live RSSI printing (for calibrating thresholds)\n"
        "  near <dBm>  unlock when filtered RSSI is above this (e.g. near -55)\n"
        "  far <dBm>   lock when filtered RSSI is below this (e.g. far -70)\n"
        "  wifi    show WiFi status and the web app address\n"
        "  wifi retry          try joining the hotspot again now\n"
        "  wifi auto on|off    keep looking for the hotspot while on own network\n"
        "  call    call-to-open status and allowed callers\n"
        "  call allow <name>   allow calls from name@sip.linphone.org (or a full name@domain)\n"
        "  call remove <name>  remove an allowed caller\n"
        "  pair    enter pairing mode for 2 min\n"
        "  forget  delete all paired phones");
}

namespace app {

void runCommand(String line) {
    line.trim();
    if (line.isEmpty()) return;
    console.printf("> %s\n", line.c_str());

    static bool logging = false;
    if (line.startsWith("lock ")) door::manualMove(door::Part::Lock, line.substring(5).toInt());
    else if (line.startsWith("door ")) door::manualMove(door::Part::Door, line.substring(5).toInt());
    else if (line == "rssi") presence::setLogging(logging = !logging);
    else if (line.startsWith("near ")) setThresholds(line.substring(5).toInt(), ::farDbm);
    else if (line.startsWith("far ")) setThresholds(::nearDbm, line.substring(4).toInt());
    else if (line == "open") setMode(Mode::ForceOpen);
    else if (line == "close") setMode(Mode::ForceClosed);
    else if (line == "auto") setMode(Mode::Auto);
    else if (line == "wifi") web::printStatus();
    else if (line == "wifi retry") web::retryHotspot();
    else if (line == "wifi auto on") web::setAutoRetry(true);
    else if (line == "wifi auto off") web::setAutoRetry(false);
    else if (line == "call" || line == "call list") sip::printStatus();
    else if (line.startsWith("call allow ")) sip::allow(line.substring(11));
    else if (line.startsWith("call remove ")) sip::remove(line.substring(12));
    else if (line == "pair") presence::startPairing();
    else if (line == "forget") presence::forgetAll();
    else if (line == "status") {
        console.printf("door=%s%s mode=%s lock=%ddeg door=%ddeg phones=%d\n",
                       door::stateName(door::state()), door::isManual() ? " (manual)" : "",
                       modeName(::mode), door::angle(door::Part::Lock),
                       door::angle(door::Part::Door), presence::knownPhoneCount());
        console.printf("phone=%s rssi=%d near>%d far<%d\n", ::phoneNear ? "near" : "far",
                       presence::filteredRssi(), ::nearDbm, ::farDbm);
    } else printHelp();
}

}  // namespace app

void handleSerial() {
    static String line;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n' || c == '\r') {
            app::runCommand(line);
            line = "";
        } else {
            line += c;
        }
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_PAIR_BUTTON, INPUT_PULLUP);
    delay(1500);  // give the USB serial time to connect so we don't miss boot logs
    // Read after boot: BOOT held *during* reset would put the C3 into flashing mode instead.
    bool pairButtonHeld = digitalRead(PIN_PAIR_BUTTON) == LOW;
    console.println("\n=== smart door ===");

    prefs.begin("door");
    nearDbm = prefs.getInt("near", RSSI_NEAR_DBM);
    farDbm = prefs.getInt("far", RSSI_FAR_DBM);
    console.printf("thresholds: near > %d dBm, far < %d dBm\n", nearDbm, farDbm);

    door::begin();
    presence::begin(pairButtonHeld);
    web::begin();
    sip::begin();
    printHelp();
}

void loop() {
    handleSerial();
    web::loop();
    sip::loop();
    app::checkCallTimer();
    presence::logTick();
    updateProximity();

    bool wantOpen = mode == Mode::ForceOpen || (mode == Mode::Auto && phoneNear);
    door::update(wantOpen);
    updateStatusLed();
    delay(10);
}
