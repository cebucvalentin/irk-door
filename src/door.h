#pragma once
#include <Arduino.h>

// Lock servo + door servo, sequenced by a non-blocking state machine:
// LOCKED -> UNLOCKING -> OPENING -> OPEN -> CLOSING -> LOCKING -> LOCKED
namespace door {

enum class State { Locked, Unlocking, Opening, Open, Closing, Locking, Resetting };
enum class Part { Lock, Door };

void begin();
// Call every loop. wantOpen = the door should end up open (phone near or manual override).
void update(bool wantOpen);

// Testing: move one servo to any angle. Pauses the state machine until resume().
void manualMove(Part part, int angle);
// Leave manual mode: unlock, close the door, then continue normally (lock if nobody is near).
void resume();
bool isManual();
int angle(Part part);

State state();
const char* stateName(State s);

}  // namespace door
