#include <Arduino.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "Config.h"
#include "Debouncer.h"
#include "FrameEvent.h"
#include "RfReceiver.h"
#include "LedPanel.h"
#include "BangerRound.h"

namespace {

QueueHandle_t frameQueue;
RfReceiver rf;
LedPanel led;
Debouncer debouncer;
BangerRound banger;
String serialBuffer;

// Measured on the classroom fobs. Hardcoded until runtime calibration exists.
constexpr uint8_t BUTTON_BITS[4] = {0x8, 0x4, 0x2, 0x1};  // A, B, C, D

char bitsToLetter(uint8_t bits) {
    for (int i = 0; i < 4; i++) {
        if (BUTTON_BITS[i] == bits) return static_cast<char>('A' + i);
    }
    return '?';
}

bool letterToBits(char c, uint8_t& bitsOut) {
    const int i = toupper(c) - 'A';
    if (i < 0 || i > 3) return false;
    bitsOut = BUTTON_BITS[i];
    return true;
}

void printFrame(const FrameEvent& f, Debouncer::Result result) {
    Serial.printf(
        "[%8lu] %s fob=0x%05lX bits=0x%X btn=%c -> %s\n",
        static_cast<unsigned long>(f.timestampMs),
        f.simulated ? "SIM" : "RF ",
        static_cast<unsigned long>(f.fobId),
        f.buttonBits,
        bitsToLetter(f.buttonBits),
        result == Debouncer::Result::Accepted ? "accepted" : "ignored (debounce)");
}

BangerRound::State lastPublished{};
bool hasPublished = false;

void serviceRound() {
    const uint32_t now = millis();
    BangerRound::DisplayAck ack;
    while (led.takeAck(ack)) banger.displayAck(ack,now);
    banger.tick(now);
    const auto state = banger.state(now);
    if (hasPublished && BangerRound::equal(state,lastPublished)) return;
    if (!hasPublished || state.step != lastPublished.step || state.id != lastPublished.id) {
        Serial.printf("[VOTE] %s | green=%u red=%u\n", BangerRound::name(state.phase),
                      static_cast<unsigned>(state.green), static_cast<unsigned>(state.red));
        if(state.phase==BangerRound::Phase::GreenWins) Serial.printf("[VOTE] Selected player: 0x%05lX\n",static_cast<unsigned long>(state.selected));
        if(state.phase==BangerRound::Phase::TieIntro) Serial.printf("[GAME] %s\n",state.game==BangerRound::Game::Reaction?"Reaction":state.game==BangerRound::Game::Match?"Button Match":"Memory Code");
    }
    if (!led.setRound(state)) Serial.println("[LED] Worker unavailable.");
    lastPublished=state; hasPublished=true;
}

void handleBangerVote(const FrameEvent& frame) {
    const char button = bitsToLetter(frame.buttonBits);
    const auto action = banger.press(frame.fobId, button, millis(), cfg::MASTER_FOB_ID);
    switch (action) {
        case BangerRound::Action::Counted:
        case BangerRound::Action::Changed: {
            const auto s=banger.state(millis());
            Serial.printf("[VOTE] %s 0x%05lX: green=%u red=%u\n",
                          action==BangerRound::Action::Changed?"Changed":"Accepted",
                          static_cast<unsigned long>(frame.fobId), static_cast<unsigned>(s.green), static_cast<unsigned>(s.red));
            break;
        }
        case BangerRound::Action::Duplicate: Serial.println("[VOTE] Same vote already recorded."); break;
        case BangerRound::Action::GameInput: Serial.println("[GAME] Input accepted."); break;
        case BangerRound::Action::Early: Serial.println("[GAME] False start: player excluded from this reaction game."); break;
        case BangerRound::Action::Full: Serial.println("[VOTE] Maximum 20 devices reached."); break;
        case BangerRound::Action::AlreadyRunning: Serial.println("[VOTE] Round already running."); break;
        default: break;
    }
    serviceRound();
}

void handleSimCommand(const String& args) {
    const int sep = args.indexOf(' ');
    if (sep < 0) {
        Serial.println("usage: sim <fobIdHex> <A|B|C|D|bitsHex>");
        return;
    }

    const String fobIdStr = args.substring(0, sep);
    String buttonStr = args.substring(sep + 1);
    buttonStr.trim();

    const uint32_t fobId = strtoul(fobIdStr.c_str(), nullptr, 16);

    uint8_t bits;
    if (buttonStr.length() == 1 && letterToBits(buttonStr[0], bits)) {
        // mapped above
    } else {
        bits = static_cast<uint8_t>(strtoul(buttonStr.c_str(), nullptr, 16)) & 0xF;
    }

    FrameEvent frame{
        .fobId = fobId,
        .buttonBits = bits,
        .timestampMs = millis(),
        .simulated = true,
    };
    xQueueSend(frameQueue, &frame, 0);
}

void handleDiagCommand() {
    Serial.printf("unknown/invalid frames seen: %lu\n",
                   static_cast<unsigned long>(rf.unknownFrameCount()));
}

void printHelp() {
    Serial.println("commands: sim <fobIdHex> <A|B|C|D|bitsHex> | diag");
    Serial.println("Voting: master C=start, D=reset | banger status | banger start | banger reset");
    Serial.println("LED: led connect | led test | led banger | led stop | led disconnect | led status");
}

void handleSerialLine(const String& line) {
    if (line.startsWith("led ")) {
        const String action = line.substring(4);
        LedPanel::Command command;
        if (action == "connect") command = LedPanel::Command::Connect;
        else if (action == "test") command = LedPanel::Command::Test;
        else if (action == "banger") command = LedPanel::Command::Banger;
        else if (action == "stop") command = LedPanel::Command::Stop;
        else if (action == "disconnect") command = LedPanel::Command::Disconnect;
        else if (action == "status") command = LedPanel::Command::Status;
        else { printHelp(); return; }
        if (!led.post(command)) Serial.println("[LED] Worker unavailable or command queue full.");
        return;
    }
    if (line == "banger status") {
        const auto s = banger.state(millis());
        Serial.printf("[VOTE] %s | green=%u red=%u | %u seconds\n", BangerRound::name(s.phase),
                      static_cast<unsigned>(s.green), static_cast<unsigned>(s.red), static_cast<unsigned>(s.seconds));
        Serial.printf("[GAME] points green=%u red=%u | challenge=%u\n",static_cast<unsigned>(s.greenPoints),static_cast<unsigned>(s.redPoints),static_cast<unsigned>(s.challenge));
    } else if (line == "banger start") {
        const auto phase=banger.state(millis()).phase;
        using Phase=BangerRound::Phase;
        if(phase==Phase::Ready || phase==Phase::GreenWins || phase==Phase::RedWins || phase==Phase::Draw) {
            banger.press(cfg::MASTER_FOB_ID,'C',millis(),cfg::MASTER_FOB_ID);
            serviceRound();
        } else Serial.println("[VOTE] Round already running.");
    } else if (line == "banger reset") {
        banger.reset();
        serviceRound();
    } else if (line == "diag") {
        handleDiagCommand();
    } else if (line.startsWith("sim ")) {
        handleSimCommand(line.substring(4));
    } else if (line.length() > 0) {
        printHelp();
    }
}

void pollSerial() {
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n') {
            serialBuffer.trim();
            handleSerialLine(serialBuffer);
            serialBuffer = "";
        } else if (c != '\r') {
            serialBuffer += c;
        }
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000) {
        delay(10);
    }
    Serial.println("Voting hub RF test -- commands: sim <fobIdHex> <A|B|C|D|bitsHex> | diag");

    banger.seed(esp_random());
    frameQueue = xQueueCreate(16, sizeof(FrameEvent));
    rf.begin(cfg::RF_DATA_PIN, frameQueue);
    if (!led.begin()) Serial.println("[LED] Failed to start BLE worker.");
    else serviceRound();
    printHelp();
}

void loop() {
    pollSerial();
    serviceRound();

    FrameEvent frame;
    while (xQueueReceive(frameQueue, &frame, 0) == pdTRUE) {
        const Debouncer::Result result = debouncer.check(frame);
        printFrame(frame, result);
        if (result == Debouncer::Result::Accepted) handleBangerVote(frame);
    }

    vTaskDelay(pdMS_TO_TICKS(5));
}
