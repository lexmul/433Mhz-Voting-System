#pragma once
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "BangerRound.h"

class LedPanel {
public:
    enum class Command { Connect, Test, Banger, Stop, Disconnect, Status };
    bool begin();
    bool post(Command command);
    bool setRound(const BangerRound::State& state);
    bool takeAck(BangerRound::DisplayAck& ack);
private:
    static void taskFn(void* arg);
    void run();
    QueueHandle_t displayAcks_ = nullptr;
    QueueHandle_t commands_ = nullptr;
    QueueHandle_t round_ = nullptr; // latest state only; no stale countdown backlog
};
