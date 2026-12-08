#pragma once

#include <cstdint>

// One decoded button press, from real RF or `sim`.
struct FrameEvent {
    uint32_t fobId;      // top 20 bits of the rc-switch value
    uint8_t buttonBits;  // bottom 4 bits, mapping to A/B/C/D not yet calibrated
    uint32_t timestampMs;
    bool simulated;
};
