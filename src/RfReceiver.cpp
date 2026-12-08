#include "RfReceiver.h"

#include <Arduino.h>

#include "Config.h"

void RfReceiver::begin(uint8_t dataPin, QueueHandle_t outputQueue) {
    queue_ = outputQueue;
    radio_.enableReceive(dataPin);

    xTaskCreate(taskFn, "rf_receiver", 4096, this, 2, &taskHandle_);
}

void RfReceiver::taskFn(void* arg) {
    static_cast<RfReceiver*>(arg)->loop();
}

void RfReceiver::loop() {
    for (;;) {
        if (radio_.available()) {
            const uint8_t bitLength = radio_.getReceivedBitlength();
            const uint8_t protocol = radio_.getReceivedProtocol();

            if (bitLength == cfg::EXPECTED_BIT_LENGTH && protocol == cfg::EXPECTED_PROTOCOL) {
                const uint32_t value = radio_.getReceivedValue();
                FrameEvent frame{
                    .fobId = value >> 4,
                    .buttonBits = static_cast<uint8_t>(value & 0xF),
                    .timestampMs = millis(),
                    .simulated = false,
                };
                xQueueSend(queue_, &frame, 0);
            } else {
                unknownFrameCount_++;
            }

            radio_.resetAvailable();
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
