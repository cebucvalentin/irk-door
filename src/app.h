#pragma once
#include <Arduino.h>

// Door control shared by the serial terminal and the web app (implemented in main.cpp).
namespace app {

// Auto follows the phone, the others force the door.
enum class Mode { Auto, ForceOpen, ForceClosed };

void setMode(Mode m);
Mode mode();
const char* modeName(Mode m);

bool phoneNear();
int nearDbm();
int farDbm();
// Returns false (and changes nothing) unless near > far.
bool setThresholds(int nearValue, int farValue);

// An allowed caller rang: open now, then go back to the previous mode after CALL_OPEN_MS.
void openForCall();

// Runs a terminal command (same as typing it in the serial monitor). Output goes to `console`.
void runCommand(String line);

}  // namespace app
