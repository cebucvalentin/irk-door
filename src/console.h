#pragma once
#include <Arduino.h>

// All log output goes through `console`: it's printed to the USB serial port and also kept in a
// ring buffer, so the web app's debug console can show the same thing as the serial monitor.
class Console : public Print {
public:
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t* data, size_t len) override;

    // Output written since position `since` (positions count every byte ever written).
    // Sets *next to the position to ask for next time. Older output may have been overwritten.
    String readSince(uint32_t since, uint32_t* next);

    static constexpr size_t BUFFER_SIZE = 8192;

private:
    char buffer_[BUFFER_SIZE];
    uint32_t total_ = 0;  // bytes written since boot
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

extern Console console;
