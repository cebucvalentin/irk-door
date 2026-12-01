#include "sip.h"
#include "app.h"
#include "config.h"
#include "console.h"
#include "sip_ca.h"
#include "web.h"

#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/md.h>
#include <vector>

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef SIP_USER
#define SIP_USER     ""
#define SIP_PASSWORD ""
#endif

namespace sip {
namespace {

// Disabled: no account in secrets.h. Offline: no internet / not connected yet.
enum class State { Disabled, Offline, Registering, Registered };
State state = State::Offline;

// TLS on port 443 by default: encrypted, and port 443 gets through almost any firewall.
WiFiClientSecure tlsClient;
WiFiClient plainClient;
WiFiClient& tcp = SIP_USE_TLS ? tlsClient : plainClient;
const char* TRANSPORT = SIP_USE_TLS ? "TLS" : "TCP";
Preferences prefs;
String rx;  // bytes received but not parsed yet

String callId, fromTag, instanceId;
uint32_t cseq = 1;
uint32_t nextConnectMs = 0, reconnectDelayMs = 2000;
uint32_t registeredAtMs = 0, expiresS = SIP_EXPIRES_S, lastKeepaliveMs = 0;
bool sentAuth = false;      // the last REGISTER carried credentials
bool useMd5 = false;        // SHA-256 was rejected, fall back to MD5
bool announced = false;     // printed the "ready" message for this connection

String lastCaller, lastCallId;
bool lastAllowed = false;
uint32_t lastCallMs = 0;
std::vector<String> allowed;

// ---------- small helpers ----------

String randomHex(int bytes) {
    String out;
    for (int i = 0; i < bytes; i++) {
        char b[3];
        snprintf(b, sizeof(b), "%02x", (uint8_t)esp_random());
        out += b;
    }
    return out;
}

String hashHex(mbedtls_md_type_t type, const String& text) {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(type);
    uint8_t digest[32];
    mbedtls_md(info, (const uint8_t*)text.c_str(), text.length(), digest);
    String out;
    for (int i = 0; i < mbedtls_md_get_size(info); i++) {
        char b[3];
        snprintf(b, sizeof(b), "%02x", digest[i]);
        out += b;
    }
    return out;
}

String jsonString(const String& text) {
    String out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        if ((uint8_t)c >= 0x20) out += c;
    }
    return out + "\"";
}

// "Alice <sip:alice@example.org>;tag=1" -> "alice@example.org"
String uriUserHost(const String& header) {
    int start = header.indexOf("sip:");
    if (start < 0) start = header.indexOf("sips:") >= 0 ? header.indexOf("sips:") + 1 : -1;
    if (start < 0) return "";
    start += 4;
    int end = start;
    while (end < (int)header.length() && strchr(">;? ", header[end]) == nullptr) end++;
    String out = header.substring(start, end);
    out.toLowerCase();
    return out;
}

String normalize(String who) {
    who.trim();
    who.toLowerCase();
    if (who.startsWith("sip:")) who.remove(0, 4);
    if (who.length() && who.indexOf('@') < 0) who += String("@") + SIP_DOMAIN;
    return who;
}

// SIP_USER may be "name", "name@domain" or "sip:name@domain": we only need "name".
String user() {
    String u = SIP_USER;
    u.trim();
    if (u.startsWith("sip:")) u.remove(0, 4);
    int at = u.indexOf('@');
    if (at >= 0) u.remove(at);
    return u;
}

String myAddress() { return user() + "@" + SIP_DOMAIN; }

// ---------- SIP messages ----------

struct Message {
    String startLine;
    std::vector<std::pair<String, String>> headers;  // in order, original names

    bool isResponse() const { return startLine.startsWith("SIP/2.0 "); }
    int status() const { return startLine.substring(8, 11).toInt(); }
    String method() const { return startLine.substring(0, startLine.indexOf(' ')); }

    // Full or compact header name, e.g. ("Call-ID", "i").
    String get(const char* name, const char* compact = nullptr) const {
        for (auto& h : headers) {
            if (h.first.equalsIgnoreCase(name) || (compact && h.first.equalsIgnoreCase(compact))) return h.second;
        }
        return "";
    }
};

// Value of `name=` in a header, quoted or not.
String param(const String& header, const char* name) {
    String key = String(name) + "=";
    int i = 0;
    while ((i = header.indexOf(key, i)) >= 0) {
        // Must be a whole parameter name, not the end of a longer one (e.g. "cnonce" vs "nonce").
        if (i == 0 || strchr(" ,;", header[i - 1])) break;
        i += key.length();
    }
    if (i < 0) return "";
    i += key.length();
    if (header[i] == '"') {
        int end = header.indexOf('"', i + 1);
        return header.substring(i + 1, end);
    }
    int end = i;
    while (end < (int)header.length() && strchr(",; ", header[end]) == nullptr) end++;
    return header.substring(i, end);
}

void send(const String& text) {
    if (tcp.write((const uint8_t*)text.c_str(), text.length()) != text.length()) {
        console.println("[call] connection lost while sending");
        tcp.stop();
    }
}

// challenge = the server's WWW-Authenticate header for the algorithm we picked, or "" for none.
void sendRegister(const String& challenge = "") {
    String uri = String("sip:") + SIP_DOMAIN;
    // The server routes replies and calls by the connection itself (rport + outbound), so the exact
    // local port in Via/Contact doesn't matter; the TLS client doesn't expose it.
    String local = WiFi.localIP().toString() + ":" + String(SIP_USE_TLS ? 5061 : tcp.localPort());
    String msg = "REGISTER " + uri + " SIP/2.0\r\n";
    msg += "Via: SIP/2.0/" + String(TRANSPORT) + " " + local + ";branch=z9hG4bK" + randomHex(8) + ";rport\r\n";
    msg += "Max-Forwards: 70\r\n";
    msg += "From: <sip:" + myAddress() + ">;tag=" + fromTag + "\r\n";
    msg += "To: <sip:" + myAddress() + ">\r\n";
    msg += "Call-ID: " + callId + "\r\n";
    msg += "CSeq: " + String(cseq++) + " REGISTER\r\n";
    // +sip.instance/reg-id (RFC 5626): lets the server send calls back down this same connection.
    msg += "Contact: <sip:" + user() + "@" + local + ";transport=" + String(SIP_USE_TLS ? "tls" : "tcp") + ">;+sip.instance=\"<" +
           instanceId + ">\";reg-id=1\r\n";
    msg += "Supported: outbound, path\r\n";
    msg += "Expires: " + String(SIP_EXPIRES_S) + "\r\n";
    msg += "Allow: INVITE, ACK, CANCEL, BYE, OPTIONS\r\n";
    msg += "User-Agent: SmartDoor/1.0\r\n";

    sentAuth = challenge.length() > 0;
    if (sentAuth) {
        String realm = param(challenge, "realm"), nonce = param(challenge, "nonce");
        String opaque = param(challenge, "opaque"), algorithm = param(challenge, "algorithm");
        mbedtls_md_type_t type = algorithm.equalsIgnoreCase("SHA-256") ? MBEDTLS_MD_SHA256 : MBEDTLS_MD_MD5;
        String cnonce = randomHex(8), nc = "00000001";
        // RFC 7616 digest: response = H(H(user:realm:pass):nonce:nc:cnonce:qop:H(method:uri))
        String ha1 = hashHex(type, user() + ":" + realm + ":" + SIP_PASSWORD);
        String ha2 = hashHex(type, "REGISTER:" + uri);
        String response = hashHex(type, ha1 + ":" + nonce + ":" + nc + ":" + cnonce + ":auth:" + ha2);
        msg += "Authorization: Digest username=\"" + user() + "\", realm=\"" + realm +
               "\", nonce=\"" + nonce + "\", uri=\"" + uri + "\", response=\"" + response +
               "\", algorithm=" + (algorithm.length() ? algorithm : "MD5") + ", cnonce=\"" + cnonce +
               "\", qop=auth, nc=" + nc + (opaque.length() ? ", opaque=\"" + opaque + "\"" : "") + "\r\n";
    }
    msg += "Content-Length: 0\r\n\r\n";
    send(msg);
}

// Replies to a request, copying the headers a SIP response must echo back.
void reply(const Message& req, const char* status) {
    String msg = String("SIP/2.0 ") + status + "\r\n";
    for (auto& h : req.headers) {
        String name = h.first;
        name.toLowerCase();
        if (name == "via" || name == "v" || name == "from" || name == "f" || name == "call-id" ||
            name == "i" || name == "cseq") {
            msg += h.first + ": " + h.second + "\r\n";
        } else if (name == "to" || name == "t") {
            msg += h.first + ": " + h.second + (param(h.second, "tag").length() ? "" : ";tag=" + randomHex(4)) + "\r\n";
        }
    }
    msg += "Server: SmartDoor/1.0\r\nContent-Length: 0\r\n\r\n";
    send(msg);
}

void fail(const char* why, uint32_t retryMs) {
    console.printf("[call] %s\n", why);
    tcp.stop();
    state = State::Offline;
    nextConnectMs = millis() + retryMs;
}

void handleResponse(const Message& res) {
    if (!res.get("CSeq").endsWith("REGISTER")) return;
    int code = res.status();
    if (code == 200) {
        // The server may grant a shorter registration than we asked for.
        String contact = res.get("Contact", "m");
        uint32_t granted = param(contact, "expires").toInt();
        if (!granted) granted = res.get("Expires").toInt();
        expiresS = granted ? granted : SIP_EXPIRES_S;
        registeredAtMs = millis();
        state = State::Registered;
        reconnectDelayMs = 2000;
        if (!announced) {
            console.printf("[call] ready: call sip:%s from an allowed account to open the door\n",
                           myAddress().c_str());
            announced = true;
        }
    } else if (code == 401 || code == 407) {
        if (sentAuth && !useMd5) {
            useMd5 = true;  // the account may only have an MD5 password hash: try that
        } else if (sentAuth) {
            fail("sign-in rejected: check SIP_USER / SIP_PASSWORD in secrets.h", 60000);
            useMd5 = false;
            return;
        }
        // Pick the challenge matching the algorithm we want.
        String chosen;
        for (auto& h : res.headers) {
            if (!h.first.equalsIgnoreCase("WWW-Authenticate") && !h.first.equalsIgnoreCase("Proxy-Authenticate")) continue;
            String algorithm = param(h.second, "algorithm");
            bool md5 = algorithm.length() == 0 || algorithm.equalsIgnoreCase("MD5");
            if (md5 == useMd5 || chosen.isEmpty()) chosen = h.second;
            if (md5 == useMd5) break;
        }
        sendRegister(chosen);
    } else if (code >= 300) {
        String why = "sign-in failed: " + res.startLine.substring(8);
        fail(why.c_str(), 60000);
    }
}

void handleInvite(const Message& req) {
    reply(req, "603 Decline");  // never answer: no audio, and the caller isn't charged
    String callIdHeader = req.get("Call-ID", "i");
    if (callIdHeader == lastCallId && millis() - lastCallMs < 30000) return;  // same call, forked twice
    lastCallId = callIdHeader;
    lastCallMs = millis();

    lastCaller = uriUserHost(req.get("From", "f"));
    lastAllowed = std::find(allowed.begin(), allowed.end(), lastCaller) != allowed.end();
    if (lastAllowed) {
        console.printf("[call] call from %s: allowed, opening\n", lastCaller.c_str());
        app::openForCall();
    } else {
        console.printf("[call] call from %s: not allowed (to allow: call allow %s)\n", lastCaller.c_str(),
                       lastCaller.c_str());
    }
}

void handleRequest(const Message& req) {
    String method = req.method();
    if (method == "INVITE") handleInvite(req);
    else if (method == "ACK") return;  // acknowledges our 603, nothing to do
    else if (method == "CANCEL" || method == "OPTIONS" || method == "BYE" || method == "NOTIFY" ||
             method == "MESSAGE" || method == "INFO") reply(req, "200 OK");
    else reply(req, "405 Method Not Allowed");
}

// Splits the TCP stream into SIP messages (header block + Content-Length body).
void readMessages() {
    uint8_t buf[512];
    while (tcp.available()) {
        int n = tcp.read(buf, sizeof(buf));
        if (n <= 0) break;
        rx.concat((const char*)buf, n);
    }
    while (true) {
        while (rx.startsWith("\r\n")) rx.remove(0, 2);  // keep-alive replies
        int end = rx.indexOf("\r\n\r\n");
        if (end < 0) {
            if (rx.length() > 16384) rx = "";  // garbage, resync
            return;
        }
        Message msg;
        int lineStart = 0;
        while (lineStart < end) {
            int lineEnd = rx.indexOf("\r\n", lineStart);
            if (lineEnd < 0 || lineEnd > end) lineEnd = end;
            String line = rx.substring(lineStart, lineEnd);
            lineStart = lineEnd + 2;
            if (msg.startLine.isEmpty()) { msg.startLine = line; continue; }
            int colon = line.indexOf(':');
            if (colon < 0) continue;
            String name = line.substring(0, colon), value = line.substring(colon + 1);
            name.trim();
            value.trim();
            msg.headers.push_back({name, value});
        }
        int bodyLength = msg.get("Content-Length", "l").toInt();
        if ((int)rx.length() < end + 4 + bodyLength) return;  // body not complete yet
        rx.remove(0, end + 4 + bodyLength);  // we never need SIP bodies (SDP etc.)

        if (msg.isResponse()) handleResponse(msg);
        else handleRequest(msg);
    }
}

void loadAllowed() {
    allowed.clear();
    if (!prefs.isKey("allow")) return;  // nothing saved yet (avoids an NVS error in the log)
    String all = prefs.getString("allow", "");
    int start = 0;
    while (start < (int)all.length()) {
        int end = all.indexOf('\n', start);
        if (end < 0) end = all.length();
        String who = all.substring(start, end);
        if (who.length()) allowed.push_back(who);
        start = end + 1;
    }
}

void saveAllowed() {
    String all;
    for (auto& who : allowed) all += who + "\n";
    prefs.putString("allow", all);
}

}  // namespace

void begin() {
    prefs.begin("sip");
    loadAllowed();
    if (user().isEmpty()) {
        state = State::Disabled;
        console.println("[call] no SIP_USER in secrets.h, call-to-open disabled");
        return;
    }
    String mac = WiFi.macAddress();
    mac.replace(":", "");
    mac.toLowerCase();
    instanceId = "urn:uuid:00000000-0000-4000-8000-" + mac;  // stable per board
    if (SIP_USE_TLS) tlsClient.setCACert(SIP_ROOT_CA);
    callId = randomHex(12) + "@smartdoor";
    fromTag = randomHex(6);
}

void loop() {
    if (state == State::Disabled) return;

    // Only possible with internet, i.e. on the hotspot (not on the door's own network).
    if (!web::onHotspot()) {
        if (tcp.connected()) tcp.stop();
        state = State::Offline;
        return;
    }

    if (!tcp.connected()) {
        if (state != State::Offline) {
            console.println("[call] disconnected, reconnecting...");
            state = State::Offline;
            nextConnectMs = millis() + 1000;
        }
        if ((int32_t)(millis() - nextConnectMs) < 0) return;
        rx = "";
        announced = false;
        // Call connect() on the concrete client, so it's explicit which transport is used.
        bool ok = SIP_USE_TLS ? tlsClient.connect(SIP_DOMAIN, SIP_TLS_PORT, 6000)
                              : plainClient.connect(SIP_DOMAIN, SIP_TCP_PORT, 6000);
        if (!ok) {
            console.printf("[call] can't reach %s, retrying in %lus\n", SIP_DOMAIN, reconnectDelayMs / 1000);
            nextConnectMs = millis() + reconnectDelayMs;
            reconnectDelayMs = min<uint32_t>(reconnectDelayMs * 2, 60000);
            return;
        }
        if (!SIP_USE_TLS) plainClient.setNoDelay(true);
        state = State::Registering;
        lastKeepaliveMs = millis();
        sendRegister();
        return;
    }

    readMessages();

    // Renew the registration before it expires.
    if (state == State::Registered && millis() - registeredAtMs > expiresS * 800UL) {
        state = State::Registering;
        sendRegister();
    }
    // Keep the mobile network's NAT from dropping the idle connection (RFC 5626 CRLF ping).
    if (millis() - lastKeepaliveMs > SIP_KEEPALIVE_MS) {
        lastKeepaliveMs = millis();
        send("\r\n\r\n");
    }
}

void printStatus() {
    const char* names[] = {"disabled (no SIP_USER in secrets.h)", "offline", "signing in", "ready"};
    console.printf("call: %s, address sip:%s (%s)\n", names[(int)state], myAddress().c_str(), TRANSPORT);
    if (lastCaller.length()) {
        console.printf("call: last caller %s (%s)\n", lastCaller.c_str(), lastAllowed ? "allowed" : "not allowed");
    }
    listAllowed();
}

void allow(String who) {
    who = normalize(who);
    if (who.isEmpty()) return;
    if (std::find(allowed.begin(), allowed.end(), who) == allowed.end()) {
        if (allowed.size() >= 10) {
            console.println("[call] allowed list is full (10), remove someone first");
            return;
        }
        allowed.push_back(who);
        saveAllowed();
    }
    console.printf("[call] allowed %s (saved)\n", who.c_str());
}

void remove(String who) {
    who = normalize(who);
    auto it = std::find(allowed.begin(), allowed.end(), who);
    if (it == allowed.end()) {
        console.printf("[call] %s is not on the list\n", who.c_str());
        return;
    }
    allowed.erase(it);
    saveAllowed();
    console.printf("[call] removed %s (saved)\n", who.c_str());
}

void listAllowed() {
    if (allowed.empty()) {
        console.println("call: nobody allowed yet (call allow <name>)");
        return;
    }
    console.println("call: allowed callers:");
    for (auto& who : allowed) console.printf("  %s\n", who.c_str());
}

String statusJson() {
    String list;
    for (auto& who : allowed) list += (list.length() ? "," : "") + jsonString(who);
    return String("{\"enabled\":") + (state != State::Disabled ? "true" : "false") +
           ",\"registered\":" + (state == State::Registered ? "true" : "false") +
           ",\"address\":" + jsonString(state == State::Disabled ? "" : myAddress()) +
           ",\"lastCaller\":" + jsonString(lastCaller) +
           ",\"lastAllowed\":" + (lastAllowed ? "true" : "false") + ",\"allowed\":[" + list + "]}";
}

}  // namespace sip
