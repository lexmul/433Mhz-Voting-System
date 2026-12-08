#pragma once

#include <cstdint>

namespace cfg {

// RXB6 DATA pin. Not a strapping pin (0/3/45/46) or native USB pin (19/20).
constexpr uint8_t RF_DATA_PIN = 4;

// Ignore a repeat frame from the same fob within this window.
// A different button from the same fob within the window is still a new vote.
constexpr uint32_t DEBOUNCE_WINDOW_MS = 1000;

// EV1527 frames rc-switch must match to be considered valid.
constexpr uint8_t EXPECTED_BIT_LENGTH = 24;
constexpr uint8_t EXPECTED_PROTOCOL = 1;

} // namespace cfg
