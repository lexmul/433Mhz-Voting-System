#pragma once

#include <cstdint>
#include <vector>

#include "Config.h"
#include "FrameEvent.h"

// Per-fob debounce: a repeat of the same button within the window is
// dropped. A different button from the same fob within the window still
// counts as a new vote. Plain C++, no Arduino dependency.
class Debouncer {
public:
    enum class Result { Accepted, DuplicateIgnored };

    Result check(const FrameEvent& frame) {
        for (auto& entry : lastSeen_) {
            if (entry.fobId != frame.fobId) continue;

            const bool sameButton = entry.buttonBits == frame.buttonBits;
            const uint32_t elapsed = frame.timestampMs - entry.timestampMs;
            const bool withinWindow = elapsed < cfg::DEBOUNCE_WINDOW_MS;

            if (sameButton && withinWindow) {
                entry.timestampMs = frame.timestampMs;
                return Result::DuplicateIgnored;
            }

            entry.buttonBits = frame.buttonBits;
            entry.timestampMs = frame.timestampMs;
            return Result::Accepted;
        }

        lastSeen_.push_back({frame.fobId, frame.buttonBits, frame.timestampMs});
        return Result::Accepted;
    }

private:
    struct Entry {
        uint32_t fobId;
        uint8_t buttonBits;
        uint32_t timestampMs;
    };

    std::vector<Entry> lastSeen_;
};
