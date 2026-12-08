#include "LedPanel.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/event_groups.h>
#include <cstring>
#include "Config.h"
#include "LedFrames.h"
#include "BangerRound.h"
#include "Scoreboard.h"
#include "GameFrames.h"

namespace {
constexpr char SERVICE[] = "000000fa-0000-1000-8000-00805f9b34fb";
constexpr char WRITE[] = "0000fa02-0000-1000-8000-00805f9b34fb";
constexpr char NOTIFY[] = "0000fa03-0000-1000-8000-00805f9b34fb";
constexpr uint8_t first[] = {0x08,0x00,0x01,0x80,0x0E,0x06,0x32,0x00};
constexpr uint8_t second[] = {0x04,0x00,0x05,0x80};
constexpr uint8_t validation[] = {0x05,0x00,0x00,0x01,0x00};
constexpr uint8_t ack1[] = {0x0C,0x00,0x01,0x80,0x81,0x06,0x32,0,0,1,0,1};
constexpr uint8_t ack1Alt[] = {0x0B,0x00,0x01,0x80,0x83,0x06,0x32,0,0,1,0};
constexpr uint8_t ack2[] = {0x08,0x00,0x05,0x80,0x0B,0x03,0x07,0x02};
constexpr uint8_t ack2Alt[] = {0x08,0x00,0x05,0x80,0x0E,0x03,0x07,0x01};
constexpr uint8_t ack3[] = {0x05,0x00,0x02,0x00,0x03};
constexpr EventBits_t A1 = BIT0, A2 = BIT1, A3 = BIT2;
EventGroupHandle_t acks = nullptr;
NimBLEClient* client = nullptr;
NimBLERemoteCharacteristic* writer = nullptr;
bool primed = false;
unsigned framesSent = 0;

template <size_t N> bool matches(const uint8_t* p, size_t n, const uint8_t (&expected)[N]) {
    return n == N && memcmp(p, expected, N) == 0;
}
void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
    if (matches(data,len,ack1) || matches(data,len,ack1Alt)) xEventGroupSetBits(acks,A1);
    else if (matches(data,len,ack2) || matches(data,len,ack2Alt)) xEventGroupSetBits(acks,A2);
    else if (matches(data,len,ack3)) xEventGroupSetBits(acks,A3);
}
bool connected() { return client && client->isConnected() && writer; }
void disconnectPanel() {
    writer = nullptr; primed = false; framesSent = 0;
    if (client) {
        if (client->isConnected()) client->disconnect();
        NimBLEDevice::deleteClient(client);
        client = nullptr;
    }
}
bool connectPanel() {
    if (connected()) { Serial.println("[LED] Already connected."); return true; }
    disconnectPanel();
    Serial.println("[LED] Scanning for panel...");
    auto* scan = NimBLEDevice::getScan();
    scan->setActiveScan(true);
    auto results = scan->getResults(cfg::LED_SCAN_MS);
    const NimBLEAdvertisedDevice* found = nullptr;
    for (int i=0; i<results.getCount(); ++i) {
        auto* device = results.getDevice(i);
        if (device->getName() == cfg::LED_NAME || device->getAddress().toString() == cfg::LED_ADDRESS) {
            found = device; break;
        }
    }
    if (!found) { Serial.println("[LED] Panel not found. Try 'led connect'."); scan->clearResults(); return false; }
    Serial.printf("[LED] Found %s, RSSI %d dBm\n", found->getAddress().toString().c_str(), found->getRSSI());
    client = NimBLEDevice::createClient();
    if (!client) { scan->clearResults(); return false; }
    client->setConnectTimeout(15000);
    const bool ok = client->connect(found);
    scan->clearResults();
    if (!ok) { Serial.println("[LED] Connection failed."); disconnectPanel(); return false; }
    Serial.printf("[LED] Connected. MTU: %u\n", client->getMTU());
    auto* service = client->getService(SERVICE);
    if (!service) { Serial.println("[LED] Service not found."); disconnectPanel(); return false; }
    writer = service->getCharacteristic(WRITE);
    auto* notifier = service->getCharacteristic(NOTIFY);
    if (!writer || !writer->canWrite() || !writer->canWriteNoResponse() || !notifier || !notifier->canNotify() || !notifier->subscribe(true,onNotify)) {
        Serial.println("[LED] Characteristics or notification subscription failed."); disconnectPanel(); return false;
    }
    Serial.println("[LED] Ready. Use 'led test' or 'led banger'.");
    return true;
}
bool waitAck(EventBits_t bit) {
    return (xEventGroupWaitBits(acks,bit,pdTRUE,pdFALSE,pdMS_TO_TICKS(5000)) & bit) != 0;
}
bool prime() {
    if (primed) return true;
    xEventGroupClearBits(acks,A1|A2|A3);
    if (!writer->writeValue(first,sizeof(first),false) || !waitAck(A1)) {
        Serial.println("[LED] HANDSHAKE_STAGE_ONE failed"); return false;
    }
    Serial.println("[LED] HANDSHAKE_STAGE_ONE_OK");
    vTaskDelay(pdMS_TO_TICKS(50));
    xEventGroupClearBits(acks,A2);
    if (writer->writeValue(second,sizeof(second),false) && waitAck(A2)) Serial.println("[LED] HANDSHAKE_STAGE_TWO_OK");
    else Serial.println("[LED] HANDSHAKE_STAGE_TWO_SKIPPED");
    vTaskDelay(pdMS_TO_TICKS(50));
    primed = connected(); return primed;
}
bool sendFrame(const ledframes::Frame& frame) {
    if (!connected() || !prime()) return false;
    xEventGroupClearBits(acks,A3);
    // Match Python toolkit: one acknowledged GATT write (NimBLE uses long writes if required).
    if (!writer->writeValue(frame.data,frame.size,true) || !waitAck(A3)) {
        Serial.println("[LED] FRAME_ACK failed"); return false;
    }
    if (++framesSent >= 30) {
        framesSent = 0;
        if (!writer->writeValue(validation,sizeof(validation),false)) return false;
    }
    return true;
}
} // namespace

bool LedPanel::begin() {
    commands_ = xQueueCreate(8, sizeof(Command));
    round_ = xQueueCreate(1, sizeof(BangerRound::State));
    displayAcks_ = xQueueCreate(1, sizeof(BangerRound::DisplayAck));
    if (commands_ && round_ && displayAcks_ &&
        xTaskCreate(taskFn, "led_panel", 12288, this, 1, nullptr) == pdPASS) return true;
    if (commands_) vQueueDelete(commands_);
    if (round_) vQueueDelete(round_);
    if (displayAcks_) vQueueDelete(displayAcks_);
    commands_ = round_ = displayAcks_ = nullptr;
    return false;
}
bool LedPanel::post(Command command) { return commands_ && xQueueSend(commands_, &command, 0) == pdTRUE; }
bool LedPanel::setRound(const BangerRound::State& state) {
    return round_ && xQueueOverwrite(round_, &state) == pdPASS;
}
bool LedPanel::takeAck(BangerRound::DisplayAck& ack) {
    return displayAcks_ && xQueueReceive(displayAcks_, &ack, 0) == pdTRUE;
}
void LedPanel::taskFn(void* arg) { static_cast<LedPanel*>(arg)->run(); }
void LedPanel::run() {
    acks = xEventGroupCreate();
    if (!acks) { Serial.println("[LED] Cannot allocate ACK events."); vTaskDelete(nullptr); return; }
    NimBLEDevice::init("VotingHub-LED");
    NimBLEDevice::setMTU(517);
    using Phase = BangerRound::Phase;
    enum class Mode { Auto, ManualAnimation, Idle };
    Mode mode = Mode::Auto;
    BangerRound::State state = BangerRound().state(0);
    static Scoreboard scoreboard; // reuse buffers; keep large arrays off task stack
    bool dirty = true, backoff = false;
    uint32_t retrySince = 0, frameDue = 0;
    size_t index = 0, manualIndex = 0;

    auto takeLatestRound = [&]() {
        BangerRound::State latest;
        if (xQueueReceive(round_, &latest, 0) != pdTRUE) return;
        if (latest.id != state.id || latest.step != state.step) {
            index = 0;
            frameDue = millis();
        }
        state = latest;
        mode = Mode::Auto;
        dirty = true;
    };
    auto failed = [&]() {
        disconnectPanel(); backoff = true; retrySince = millis(); dirty = true;
    };
    constexpr size_t winCount = sizeof(gameframes::win)/sizeof(gameframes::win[0]);
    for (;;) {
        takeLatestRound();
        Command command;
        if (xQueueReceive(commands_, &command, pdMS_TO_TICKS(40)) == pdTRUE) {
            switch (command) {
                case Command::Connect:
                    mode = Mode::Auto; dirty = true; backoff = false; frameDue=millis(); break;
                case Command::Test:
                    mode = Mode::Idle;
                    if (connectPanel()) {
                        if (sendFrame(ledframes::test)) Serial.println("[LED] FRAME_ACK_OK: green OK test.");
                        else disconnectPanel();
                    }
                    break;
                case Command::Banger:
                    mode = connectPanel() ? Mode::ManualAnimation : Mode::Idle;
                    manualIndex = 0; frameDue = millis(); break;
                case Command::Stop:
                    mode = Mode::Idle;
                    if (connected() && !sendFrame(ledframes::blank)) disconnectPanel();
                    Serial.println("[LED] Animation stopped."); break;
                case Command::Disconnect:
                    mode = Mode::Idle; disconnectPanel(); Serial.println("[LED] Disconnected."); break;
                case Command::Status:
                    Serial.printf("[LED] %s; mode=%s; %s; green=%u red=%u\n", connected()?"connected":"disconnected",
                        mode == Mode::Auto ? "automatic" : (mode == Mode::ManualAnimation ? "manual animation" : "idle"),
                        BangerRound::name(state.phase), static_cast<unsigned>(state.green), static_cast<unsigned>(state.red)); break;
            }
        }
        takeLatestRound();
        if (mode == Mode::Auto) {
            if (!connected()) dirty = true;
            const bool teamResult = state.game != BangerRound::Game::None;
            const size_t resultLength = state.phase == Phase::GreenWins ? winCount + (teamResult ? 1 : 0) + 1 :
                state.phase == Phase::RedWins && teamResult ? 2 : 0;
            const bool pending = index < resultLength;
            if (!dirty && !pending) continue;
            if (backoff && millis()-retrySince < 2000) continue;
            if (pending && static_cast<int32_t>(millis()-frameDue)<0) continue;
            backoff = false;
            if (!connected() && !connectPanel()) { failed(); continue; }
            takeLatestRound();
            // Re-evaluate the current state after the possibly slow BLE connection.
            const bool team = state.game != BangerRound::Game::None;
            ledframes::Frame frame;
            bool advance=false;
            switch (state.phase) {
                case Phase::Ready: frame=gameframes::ready; break;
                case Phase::Voting: frame=scoreboard.render(state.green,state.red,state.seconds); break;
                case Phase::GreenWins: {
                    const size_t offset=team?1:0;
                    if (team && index==0) {frame=scoreboard.teamWin(true);advance=true;}
                    else if (index<offset+winCount) {frame=gameframes::win[index-offset];advance=true;}
                    else {frame=scoreboard.selected(state.selected);advance=index==offset+winCount;}
                    break;
                }
                case Phase::RedWins:
                    if(team && index==0){frame=scoreboard.teamWin(false);advance=true;}
                    else {frame=gameframes::loss;advance=team&&index==1;}
                    break;
                default: frame=scoreboard.game(state); break;
            }
            if (!sendFrame(frame)) { failed(); continue; }
            if (BangerRound::needsAck(state.phase)) {
                BangerRound::DisplayAck ack{state.id,state.step};
                xQueueOverwrite(displayAcks_,&ack);
            }
            dirty = false;
            if(advance){++index;frameDue=millis()+frame.holdMs;}
        } else if (mode == Mode::ManualAnimation && static_cast<int32_t>(millis()-frameDue)>=0) {
            const auto& frame = gameframes::win[manualIndex];
            if (!sendFrame(frame)) {
                mode = Mode::Idle; disconnectPanel();
                Serial.println("[LED] Animation failed. Retry with 'led banger'.");
            } else {
                manualIndex=(manualIndex+1)%winCount;
                frameDue=millis()+frame.holdMs;
            }
        }
    }
}
