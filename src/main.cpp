#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "Config.h"
#include "Debouncer.h"
#include "FrameEvent.h"
#include "RfReceiver.h"

namespace {

QueueHandle_t frameQueue;
RfReceiver rf;
Debouncer debouncer;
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

void handleSerialLine(const String& line) {
    if (line == "diag") {
        handleDiagCommand();
    } else if (line.startsWith("sim ")) {
        handleSimCommand(line.substring(4));
    } else if (line.length() > 0) {
        Serial.println("commands: sim <fobIdHex> <A|B|C|D|bitsHex> | diag");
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

    frameQueue = xQueueCreate(16, sizeof(FrameEvent));
    rf.begin(cfg::RF_DATA_PIN, frameQueue);
}

void loop() {
    pollSerial();

    FrameEvent frame;
    while (xQueueReceive(frameQueue, &frame, 0) == pdTRUE) {
        const Debouncer::Result result = debouncer.check(frame);
        printFrame(frame, result);
    }

    vTaskDelay(pdMS_TO_TICKS(5));
}
