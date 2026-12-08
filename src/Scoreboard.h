#pragma once
#include "LedFrames.h"
#include "BangerRound.h"
#include <cstdint>
#include <cstddef>

// Owns a reusable PNG/packet buffer. Only used by the BLE worker.
class Scoreboard {
public:
    ledframes::Frame render(uint8_t green, uint8_t red, uint8_t seconds);
    ledframes::Frame game(const BangerRound::State& state);
    ledframes::Frame teamWin(bool green);
    ledframes::Frame selected(uint32_t fob);
private:
    static constexpr size_t RawSize=16*(1+64*3);
    uint8_t raw_[RawSize]{};
    uint8_t packet_[4096]{};
    void pixel(int x,int y,uint32_t color);
    void digits(unsigned n,int center,uint32_t color,bool twoDigits);
    void text(const char* s,int y,uint32_t color);
    size_t encode();
};
