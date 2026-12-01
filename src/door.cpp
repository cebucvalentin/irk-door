#include "console.h"
#include "door.h"
#include "config.h"

#include <ESP32Servo.h>

namespace door {
namespace {

constexpr int SERVO_MIN_US = 500, SERVO_MAX_US = 2400;  // pulse widths for 0 and 180 deg

// Moves a servo with an eased (slow-fast-slow) motion and stops its pulses once it has arrived.
// Positions are computed from elapsed time, so a slow loop() iteration can't make it stutter.
class SmoothServo {
public:
    void begin(int pin, int angle) {
        pin_ = pin;
        from_ = pos_ = target_ = angle;
        servo_.setPeriodHertz(50);
        servo_.attach(pin_, SERVO_MIN_US, SERVO_MAX_US);
        write();  // actual start position is unknown, so this first move is a jump
        moveStartMs_ = arrivedMs_ = millis();
        durationMs_ = 0;
    }

    void moveTo(int angle) {
        if (angle == target_) return;
        from_ = pos_;  // start from wherever we are, even mid-move
        target_ = angle;
        moveStartMs_ = millis();
        // Duration from the configured speed; the easing makes the middle of the move ~1.5x faster.
        durationMs_ = max<uint32_t>(150, fabsf(target_ - from_) * 1000.0f / SERVO_SPEED_DEG_PER_S);
        if (!powered_) write();
    }

    void tick() {
        uint32_t now = millis();
        if (pos_ != target_) {
            if (now - lastWriteMs_ < SERVO_FRAME_MS) return;  // one update per PWM frame
            lastWriteMs_ = now;
            float t = min(1.0f, (now - moveStartMs_) / (float)durationMs_);
            float eased = t * t * (3 - 2 * t);  // smoothstep: gentle start and stop
            pos_ = t >= 1 ? target_ : from_ + (target_ - from_) * eased;
            write();
            if (pos_ == target_) arrivedMs_ = now;
        } else if (SERVO_DETACH_WHEN_IDLE && powered_ && done()) {
            // Stop the pulses but stay attached. Re-attaching would make the library send one
            // 90 deg pulse first, which shows up as a twitch at the start of every move.
            servo_.release();
            powered_ = false;
        }
    }

    int angle() const { return lroundf(pos_); }

    bool done() const { return pos_ == target_ && millis() - arrivedMs_ >= SERVO_SETTLE_MS; }

private:
    // Microseconds instead of whole degrees: finer steps, smoother motion.
    void write() {
        servo_.writeMicroseconds(lroundf(SERVO_MIN_US + pos_ / 180.0f * (SERVO_MAX_US - SERVO_MIN_US)));
        powered_ = true;
    }

    Servo servo_;
    int pin_ = -1;
    float from_ = 0, pos_ = 0;
    int target_ = 0;
    bool powered_ = false;
    uint32_t moveStartMs_ = 0, durationMs_ = 0, lastWriteMs_ = 0, arrivedMs_ = 0;
};

SmoothServo lockServo;
SmoothServo doorServo;
State current = State::Locked;
uint32_t enteredMs = 0;
bool warnedNotClosed = false;
bool manual = false;

void enter(State s) {
    console.printf("[door] %s -> %s\n", stateName(current), stateName(s));
    current = s;
    enteredMs = millis();
}

uint32_t elapsed() { return millis() - enteredMs; }

bool doorClosed() {
    return !USE_DOOR_SENSOR || digitalRead(PIN_DOOR_SENSOR) == LOW;
}

}  // namespace

void begin() {
    if (USE_DOOR_SENSOR) pinMode(PIN_DOOR_SENSOR, INPUT_PULLUP);
    // Assume the door starts closed; move both servos to a known position.
    // Staggered so both servos don't draw their startup current at once.
    doorServo.begin(PIN_SERVO_DOOR, DOOR_ANGLE_CLOSED);
    delay(500);
    lockServo.begin(PIN_SERVO_LOCK, LOCK_ANGLE_LOCKED);
}

void update(bool wantOpen) {
    lockServo.tick();
    doorServo.tick();
    if (manual) return;

    // Only one servo moves at a time, which keeps the peak current low.
    switch (current) {
    case State::Locked:
        if (wantOpen) {
            lockServo.moveTo(LOCK_ANGLE_UNLOCKED);
            enter(State::Unlocking);
        }
        break;

    case State::Unlocking:
        if (lockServo.done()) {
            doorServo.moveTo(DOOR_ANGLE_OPEN);
            enter(State::Opening);
        }
        break;

    case State::Opening:
        if (doorServo.done()) enter(State::Open);
        break;

    case State::Open:
        if (!wantOpen) {
            doorServo.moveTo(DOOR_ANGLE_CLOSED);
            warnedNotClosed = false;
            enter(State::Closing);
        }
        break;

    case State::Closing:
        if (wantOpen) {  // phone came back before we locked: reopen
            doorServo.moveTo(DOOR_ANGLE_OPEN);
            enter(State::Opening);
        } else if (doorServo.done() && doorClosed()) {
            lockServo.moveTo(LOCK_ANGLE_LOCKED);
            enter(State::Locking);
        } else if (elapsed() >= CLOSE_TIMEOUT_MS && !warnedNotClosed) {
            // Never lock with the door open: the bolt would hit the frame.
            console.println("[door] WARNING: sensor says door is not closed, not locking");
            warnedNotClosed = true;
        }
        break;

    case State::Locking:
        if (lockServo.done()) enter(State::Locked);
        break;

    case State::Resetting:  // after manual mode: lock is going to unlocked, then close the door
        if (lockServo.done()) {
            doorServo.moveTo(DOOR_ANGLE_CLOSED);
            warnedNotClosed = false;
            enter(State::Closing);
        }
        break;
    }
}

void manualMove(Part part, int angle) {
    angle = constrain(angle, 0, 180);
    if (!manual) console.println("[door] manual mode: state machine paused (type 'auto' to resume)");
    manual = true;
    (part == Part::Lock ? lockServo : doorServo).moveTo(angle);
    console.printf("[door] %s servo -> %d deg\n", part == Part::Lock ? "lock" : "door", angle);
}

void resume() {
    if (!manual) return;
    manual = false;
    // Servos may be anywhere: unlock first so the door can move freely, then close it.
    lockServo.moveTo(LOCK_ANGLE_UNLOCKED);
    enter(State::Resetting);
}

bool isManual() { return manual; }

int angle(Part part) { return (part == Part::Lock ? lockServo : doorServo).angle(); }

State state() { return current; }

const char* stateName(State s) {
    switch (s) {
    case State::Locked:    return "LOCKED";
    case State::Unlocking: return "UNLOCKING";
    case State::Opening:   return "OPENING";
    case State::Open:      return "OPEN";
    case State::Closing:   return "CLOSING";
    case State::Locking:   return "LOCKING";
    case State::Resetting: return "RESETTING";
    }
    return "?";
}

}  // namespace door
