#pragma once

#include <RCSwitch.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "FrameEvent.h"

// Polls rc-switch in a dedicated task and pushes valid 24-bit protocol-1
// frames onto a queue. Keeps the receive path lean: no allocations beyond
// the queue, no Serial/web calls here.
class RfReceiver {
public:
    void begin(uint8_t dataPin, QueueHandle_t outputQueue);

    uint32_t unknownFrameCount() const { return unknownFrameCount_; }

private:
    static void taskFn(void* arg);
    void loop();

    RCSwitch radio_;
    QueueHandle_t queue_ = nullptr;
    volatile uint32_t unknownFrameCount_ = 0;
    TaskHandle_t taskHandle_ = nullptr;
};
