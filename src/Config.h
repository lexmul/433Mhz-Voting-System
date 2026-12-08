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

// BK-Light 64x16 panel. NimBLE address strings are lowercase.
constexpr char LED_NAME[] = "LED_BLE_2C40A1A1";
constexpr char LED_ADDRESS[] = "b9:1f:2c:40:a1:a1";
constexpr uint32_t LED_SCAN_MS = 10000;

// Only this EV1527 fob may start (C) or reset (D) a voting round.
constexpr uint32_t MASTER_FOB_ID = 0x26732;

} // namespace cfg
