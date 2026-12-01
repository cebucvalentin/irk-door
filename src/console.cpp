#include "console.h"

Console console;

size_t Console::write(const uint8_t* data, size_t len) {
    Serial.write(data, len);
    // Called from both loop() and the BLE task, so the buffer update is guarded.
    portENTER_CRITICAL(&mux_);
    for (size_t i = 0; i < len; i++) buffer_[(total_ + i) % BUFFER_SIZE] = data[i];
    total_ += len;
    portEXIT_CRITICAL(&mux_);
    return len;
}

String Console::readSince(uint32_t since, uint32_t* next) {
    portENTER_CRITICAL(&mux_);
    uint32_t end = total_;
    portEXIT_CRITICAL(&mux_);

    uint32_t oldest = end > BUFFER_SIZE ? end - BUFFER_SIZE : 0;
    if (since > end || since < oldest) since = oldest;  // reboot or overwritten: send what we have
    *next = end;

    // Allocate outside the critical section; only copy bytes inside it.
    size_t n = end - since;
    char* copy = (char*)malloc(n + 1);
    if (!copy) return String();
    portENTER_CRITICAL(&mux_);
    for (size_t i = 0; i < n; i++) copy[i] = buffer_[(since + i) % BUFFER_SIZE];
    portEXIT_CRITICAL(&mux_);
    copy[n] = '\0';
    String out(copy);
    free(copy);
    return out;
}
