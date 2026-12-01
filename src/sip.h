#pragma once
#include <Arduino.h>

// "Call to open": a minimal SIP client. It registers the door's account with the SIP provider over
// a TCP connection the door opens itself (so it works behind the hotspot's CGNAT). Incoming calls
// are rejected without answering. If the caller is on the allowed list, the door opens.
namespace sip {

void begin();
void loop();
void printStatus();

// Allowed callers: "name" means name@SIP_DOMAIN, "name@domain" is used as is.
void allow(String who);
void remove(String who);
void listAllowed();

// {"enabled":..,"registered":..,"address":..,"lastCaller":..,"lastAllowed":..,"allowed":[..]}
String statusJson();

}  // namespace sip
