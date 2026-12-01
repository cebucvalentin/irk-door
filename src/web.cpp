#include "console.h"
#include "web.h"
#include "app.h"
#include "config.h"
#include "door.h"
#include "presence.h"
#include "sip.h"
#include "web_page.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID     ""
#define WIFI_PASSWORD ""
#endif

namespace web {
namespace {

WebServer server(80);
Preferences wifiPrefs;

// Connecting: trying the hotspot. Hotspot: joined it. OwnNetwork: fell back to our own access point.
enum class Net { Connecting, Hotspot, OwnNetwork };
Net net = Net::Connecting;
uint32_t phaseStartMs = 0;    // when the current state was entered
bool autoRetry = true;        // while on our own network, look for the hotspot periodically
bool scanning = false;        // background scan for the hotspot in progress
uint32_t lastScanMs = 0;
uint32_t retryAtMs = 0;       // pending "retry now" from the web app (0 = none)

bool hasHotspot() { return strlen(WIFI_SSID) > 0; }

const char* netName() {
    switch (net) {
    case Net::Connecting: return "connecting";
    case Net::Hotspot:    return "hotspot";
    case Net::OwnNetwork: return "own";
    }
    return "?";
}

// Minimal JSON string escaping for the SSID.
String jsonString(const char* text) {
    String out = "\"";
    for (const char* c = text; *c; c++) {
        if (*c == '"' || *c == '\\') out += '\\';
        out += *c;
    }
    return out + "\"";
}

void handleStatus() {
    int rssi = presence::filteredRssi();
    char rssiText[8] = "null";
    if (rssi != INT16_MIN) snprintf(rssiText, sizeof(rssiText), "%d", rssi);

    String ip = net == Net::OwnNetwork ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    char json[700];
    snprintf(json, sizeof(json),
             "{\"state\":\"%s\",\"mode\":\"%s\",\"manual\":%s,\"lockAngle\":%d,\"doorAngle\":%d,"
             "\"phoneNear\":%s,\"rssi\":%s,\"near\":%d,\"far\":%d,\"phones\":%d,\"pairing\":%s,"
             "\"wifi\":{\"net\":\"%s\",\"ssid\":%s,\"ownSsid\":%s,\"ip\":\"%s\",\"autoRetry\":%s}}",
             door::stateName(door::state()), app::modeName(app::mode()),
             door::isManual() ? "true" : "false", door::angle(door::Part::Lock),
             door::angle(door::Part::Door), app::phoneNear() ? "true" : "false", rssiText,
             app::nearDbm(), app::farDbm(), presence::knownPhoneCount(),
             presence::isPairing() ? "true" : "false", netName(), jsonString(WIFI_SSID).c_str(),
             jsonString(AP_SSID).c_str(), ip.c_str(), autoRetry ? "true" : "false");
    // Splice the call-to-open status in before the closing brace.
    String body(json);
    body.remove(body.length() - 1);
    body += ",\"call\":" + sip::statusJson() + "}";
    server.send(200, "application/json", body);
}

void handleMode() {
    String m = server.arg("m");
    if (m == "open") app::setMode(app::Mode::ForceOpen);
    else if (m == "close") app::setMode(app::Mode::ForceClosed);
    else if (m == "auto") app::setMode(app::Mode::Auto);
    else return server.send(400, "text/plain", "m must be open, close or auto");
    console.printf("[web] mode -> %s\n", m.c_str());
    handleStatus();
}

void handleThresholds() {
    if (!server.hasArg("near") || !server.hasArg("far")) {
        return server.send(400, "text/plain", "near and far are required");
    }
    if (!app::setThresholds(server.arg("near").toInt(), server.arg("far").toInt())) {
        return server.send(400, "text/plain", "near must be higher than far");
    }
    handleStatus();
}

void handleCommand() {
    app::runCommand(server.arg("c"));
    server.send(204);
}

// Debug console: returns everything logged since ?since=, plus the position to ask for next.
void handleLog() {
    uint32_t next;
    String text = console.readSince(strtoul(server.arg("since").c_str(), nullptr, 10), &next);
    server.sendHeader("X-Next", String(next));
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/plain; charset=utf-8", text);
}

// POST /api/call with action=allow|remove and who=<name or name@domain>.
void handleCall() {
    String action = server.arg("action"), who = server.arg("who");
    if (who.isEmpty()) return server.send(400, "text/plain", "who is required");
    if (action == "allow") sip::allow(who);
    else if (action == "remove") sip::remove(who);
    else return server.send(400, "text/plain", "action must be allow or remove");
    handleStatus();
}

// POST /api/wifi with action=retry, or autoRetry=0/1.
void handleWifi() {
    if (server.arg("action") == "retry") {
        // Reply first: retrying shuts down our own network, which cuts this connection.
        retryAtMs = millis() + 500;
    } else if (server.hasArg("autoRetry")) {
        setAutoRetry(server.arg("autoRetry") == "1");
    } else {
        return server.send(400, "text/plain", "action=retry or autoRetry=0/1");
    }
    handleStatus();
}

void connectHotspot() {
    scanning = false;
    WiFi.scanDelete();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setTxPower(WIFI_TX_POWER);
    net = Net::Connecting;
    phaseStartMs = millis();
    console.printf("[wifi] connecting to \"%s\"...\n", WIFI_SSID);
}

void startAccessPoint() {
    // Pure AP: while the station keeps retrying it hops channels, which makes the AP hard to see.
    // The hotspot is looked for separately with occasional scans (see checkForHotspot).
    net = Net::OwnNetwork;
    phaseStartMs = lastScanMs = millis();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.setTxPower(WIFI_TX_POWER);
    bool ok = WiFi.softAP(AP_SSID, AP_PASSWORD, 1);
    if (!ok) {
        console.println("[wifi] ERROR: could not start own WiFi network");
        return;
    }
    console.printf("[wifi] opened own WiFi \"%s\" (password \"%s\"): http://%s\n", AP_SSID,
                  AP_PASSWORD, WiFi.softAPIP().toString().c_str());
    if (hasHotspot() && autoRetry) {
        console.printf("[wifi] will look for \"%s\" every %lus (wifi auto off to disable)\n", WIFI_SSID,
                       WIFI_RETRY_INTERVAL_MS / 1000);
    }
}

// While on our own network: every WIFI_RETRY_INTERVAL_MS, scan in the background and switch to
// the hotspot if it has appeared (e.g. it was turned on after the door booted).
void checkForHotspot() {
    if (!scanning) {
        if (millis() - lastScanMs < WIFI_RETRY_INTERVAL_MS) return;
        WiFi.mode(WIFI_AP_STA);  // scanning needs the station interface; the AP stays up
        WiFi.scanNetworks(true);
        scanning = true;
        return;
    }
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    scanning = false;
    lastScanMs = millis();
    bool found = false;
    for (int i = 0; i < n; i++) found |= WiFi.SSID(i) == WIFI_SSID;
    WiFi.scanDelete();
    if (found) {
        console.printf("[wifi] \"%s\" is available now, switching to it\n", WIFI_SSID);
        connectHotspot();
    } else {
        WiFi.mode(WIFI_AP);
    }
}

// Lists nearby networks, so a wrong name or a 5 GHz-only hotspot is obvious from the serial log.
void scanAndReport() {
    console.println("[wifi] scanning...");
    int n = WiFi.scanNetworks();
    bool found = false;
    for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        bool match = ssid == WIFI_SSID;
        found |= match;
        if (i < 15 || match) {
            console.printf("[wifi]   %s \"%s\" ch%d %ddBm\n", match ? "->" : "  ", ssid.c_str(),
                          WiFi.channel(i), WiFi.RSSI(i));
        }
        if (!match && ssid.equalsIgnoreCase(WIFI_SSID)) {
            console.printf("[wifi]   ^ almost matches: names are case-sensitive, use \"%s\" in secrets.h\n",
                          ssid.c_str());
        }
    }
    if (n <= 0) console.println("[wifi]   no networks found at all: check the antenna / WIFI_TX_POWER");
    else if (!found) {
        console.printf("[wifi]   \"%s\" not found. On the iPhone: open Personal Hotspot and turn on "
                      "Maximize Compatibility (2.4 GHz)\n", WIFI_SSID);
    }
    WiFi.scanDelete();
}

void onDisconnected(arduino_event_id_t, arduino_event_info_t info) {
    static uint8_t lastReason = 0;
    uint8_t reason = info.wifi_sta_disconnected.reason;
    if (reason == lastReason) return;  // it retries constantly, only log changes
    lastReason = reason;
    const char* hint = reason == WIFI_REASON_NO_AP_FOUND ? "network not found"
                     : reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                       reason == WIFI_REASON_HANDSHAKE_TIMEOUT ? "wrong password?"
                     : reason == WIFI_REASON_AUTH_EXPIRE || reason == WIFI_REASON_ASSOC_FAIL ? "weak signal / try lower WIFI_TX_POWER"
                     : "";
    console.printf("[wifi] connect failed, reason %d %s\n", reason, hint);
}

}  // namespace

void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.setTxPower(WIFI_TX_POWER);
    WiFi.onEvent(onDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    wifiPrefs.begin("wifi");
    autoRetry = wifiPrefs.getBool("retry", true);
    if (hasHotspot()) {
        scanAndReport();
        connectHotspot();
    } else {
        console.println("[wifi] no src/secrets.h, skipping hotspot");
        startAccessPoint();
    }

    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", WEB_PAGE); });
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/mode", HTTP_POST, handleMode);
    server.on("/api/thresholds", HTTP_POST, handleThresholds);
    server.on("/api/cmd", HTTP_POST, handleCommand);
    server.on("/api/log", HTTP_GET, handleLog);
    server.on("/api/wifi", HTTP_POST, handleWifi);
    server.on("/api/call", HTTP_POST, handleCall);
    server.onNotFound([] { server.send(404, "text/plain", "not found"); });
    server.begin();

    MDNS.begin(HOSTNAME);
    MDNS.addService("http", "tcp", 80);
}

void loop() {
    server.handleClient();

    if (retryAtMs && (int32_t)(millis() - retryAtMs) >= 0) {
        retryAtMs = 0;
        retryHotspot();
    }

    bool connected = WiFi.status() == WL_CONNECTED;
    switch (net) {
    case Net::Connecting:
        if (connected) {
            net = Net::Hotspot;
            console.printf("[wifi] connected to \"%s\": open http://%s or http://%s.local\n",
                           WIFI_SSID, WiFi.localIP().toString().c_str(), HOSTNAME);
        } else if (millis() - phaseStartMs > WIFI_CONNECT_TIMEOUT_MS) {
            startAccessPoint();
        }
        break;
    case Net::Hotspot:
        if (!connected) {  // auto-reconnect keeps trying; fall back if it takes too long
            console.println("[wifi] lost hotspot, reconnecting...");
            net = Net::Connecting;
            phaseStartMs = millis();
        }
        break;
    case Net::OwnNetwork:
        if (hasHotspot() && autoRetry) checkForHotspot();
        break;
    }
}

void retryHotspot() {
    if (!hasHotspot()) {
        console.println("[wifi] no hotspot configured in src/secrets.h");
        return;
    }
    console.println("[wifi] retrying hotspot");
    connectHotspot();
}

void setAutoRetry(bool on) {
    autoRetry = on;
    wifiPrefs.putBool("retry", on);
    scanning = false;
    lastScanMs = millis();
    if (net == Net::OwnNetwork) WiFi.mode(WIFI_AP);
    console.printf("[wifi] auto-retry %s (saved)\n", on ? "on" : "off");
}

bool onHotspot() { return net == Net::Hotspot && WiFi.status() == WL_CONNECTED; }

void printStatus() {
    switch (net) {
    case Net::Hotspot:
        console.printf("wifi: connected to \"%s\", http://%s or http://%s.local\n", WIFI_SSID,
                       WiFi.localIP().toString().c_str(), HOSTNAME);
        break;
    case Net::Connecting:
        console.printf("wifi: connecting to \"%s\"...\n", WIFI_SSID);
        break;
    case Net::OwnNetwork:
        console.printf("wifi: own network \"%s\" (password \"%s\"), http://%s\n", AP_SSID, AP_PASSWORD,
                       WiFi.softAPIP().toString().c_str());
        break;
    }
    console.printf("wifi: auto-retry %s. Commands: wifi retry, wifi auto on, wifi auto off\n",
                   autoRetry ? "on" : "off");
}

}  // namespace web
