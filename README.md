# 433 MHz Voting System

A party voting game for our friend group. Everyone gets a 4-button 433 MHz key fob to vote with, an ESP32-S3 hub receives the presses, and a 64×16 Bluetooth LED panel shows the scoreboard. Each round is green team vs red team; a tie is settled with a random minigame.

Everything is controlled with a "master" fob or over USB serial. There is no web interface yet (see [Roadmap](#roadmap)).

## Hardware

| Part | Details |
|---|---|
| Hub | ESP32-S3-DevKitC-1 N16R8 |
| Receiver | RXB6 v2.0 superheterodyne, 433.92 MHz |
| Antenna | 17.3 cm straight wire on the RXB6 ANT pad |
| Fobs | 4-button EV1527 "learning code" remotes, 433.92 MHz, CR2032 (up to 20 per round, plus one master fob) |
| Display | BK-Light 64×16 LED panel, connected over Bluetooth LE |

### Wiring

```
RXB6            ESP32-S3-DevKitC-1
----            ------------------
VCC   ───────── 3V3
GND   ───────── GND
DATA  ───────── GPIO4
ANT   ───────── 17.3 cm wire (leave the other end free)
```

Power the RXB6 from **3.3 V**, not 5 V: its DATA output swings to its supply voltage, and the ESP32-S3 GPIOs are not 5 V tolerant.

The LED panel needs no wiring to the hub: just power it on within Bluetooth range.

## Getting started

### 1. Install PlatformIO

Either install the **PlatformIO IDE** extension in VS Code, or install the CLI with `pip install platformio`.

### 2. Set your master fob and LED panel

Open `src/Config.h` and set:

| Setting | What to put there |
|---|---|
| `MASTER_FOB_ID` | The fob ID of whoever runs the game. Press any button on it and copy the `fob=` value from the serial monitor. |
| `LED_NAME` / `LED_ADDRESS` | Your panel's Bluetooth name or address. The hub connects to whichever matches first. Write the address in lowercase. |

### 3. Connect the board

Plug the USB cable into the DevKitC port labelled **USB**, not the one labelled **UART**. The firmware prints over native USB, so the UART port only shows the chip's boot messages.

### 4. Build, upload and open the serial monitor

From the project folder:

```sh
pio run -t upload
pio device monitor -b 115200
```

In VS Code you can use the PlatformIO toolbar instead: ✓ builds, → uploads, and the plug icon opens the monitor.

> **Windows:** if `pio` is "not recognized", PlatformIO isn't on your PATH. Use the full path instead:
> ```powershell
> & "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -t upload
> ```

If the upload can't find the board, put it in bootloader mode: hold **BOOT**, tap **RESET**, release **BOOT**, then upload again.

### 5. Check it works

After a reset the hub prints a list of commands and starts looking for the LED panel:

```
[LED] Scanning for panel...
[LED] Found b9:1f:2c:40:a1:a1, RSSI -58 dBm
[LED] Connected. MTU: 517
```

Once connected, the panel shows the "ready" screen. Press a button on any fob and you should see:

```
[  168058] RF  fob=0x2B7C2 bits=0x8 btn=A -> accepted
```

## Playing a round

| Who | Button | Effect |
|---|---|---|
| Master fob | **C** | Start a round (only from the ready screen or after a result) |
| Master fob | **D** | Reset to the ready screen, at any time |
| Players | **A** | Vote green |
| Players | **B** | Vote red |

1. **Get ready:** after the master presses C, the panel counts down for 5 seconds.
2. **Voting (30 seconds):** the panel shows the live green and red counts and the seconds left. Players can switch teams by pressing the other button; only their latest choice counts. Up to 20 fobs can join a round.
3. **Result:**
   - **More green votes:** green wins. The panel plays a win animation and then shows the fob ID of one randomly selected green voter.
   - **More red votes:** red wins, and the panel shows a "loss" screen.
   - **Nobody voted:** the round ends as "no votes".
   - **A tie:** a random minigame decides it (see below).

### Tie-break minigames

Only fobs that voted in this round can play, and every point goes to that player's team. The panel introduces the game for 5 seconds, then:

| Game | How it works |
|---|---|
| **Reaction** | After a random 2–6 second wait the panel shows GO. The first player to press **A** wins it for their team. Pressing A before GO is a false start and that player sits out the rest of the game. If nobody presses within 7 seconds, a different game is picked. |
| **Button Match** | 5 challenges of 4 seconds each. The panel shows a letter (A, B or C), and each player gets one press per challenge: the right button scores a point. |
| **Memory Code** | The panel shows a 4-letter code of A/B/C for 5 seconds. Players then have 12 seconds to enter it. Entering the whole code correctly scores a point; one wrong press ends that player's attempt. |

The team with the most points wins. If points are equal, a different minigame is picked.

### Important: the round waits for the LED panel

The countdown and every minigame step only start their timer once the panel has actually displayed that screen, so nobody misses a GO or a code. The flip side: **if the panel isn't connected, a round stays stuck at "get ready".** Check with `led status`, and press master **D** (or type `banger reset`) to get back to the start.

## Serial output

Every fob press prints one line:

```
[  168058] RF  fob=0x2B7C2 bits=0x8 btn=A -> accepted
    │      │       │          │      │        │
    │      │       │          │      │        └ accepted, or ignored (debounce)
    │      │       │          │      └ button letter (? if unrecognised)
    │      │       │          └ raw 4-bit button code
    │      │       └ 20-bit fob ID (unique per fob, set at the factory)
    │      └ RF = real radio, SIM = injected with `sim`
    └ milliseconds since boot
```

Round, minigame and panel events follow on their own lines, tagged `[VOTE]`, `[GAME]` and `[LED]`:

```
[VOTE] voting | green=0 red=0
[VOTE] Accepted 0x2B7C2: green=1 red=0
[VOTE] green wins | green=3 red=1
[VOTE] Selected player: 0x2B7C2
```

**Debounce:** a fob repeats its code for as long as a button is held. Repeats of the same button from the same fob within 1 second are ignored. A *different* button from the same fob is always accepted.

## Serial commands

Type a command and press Enter. The monitor doesn't echo what you type, but the reply appears.

**Testing without fobs**

| Command | What it does |
|---|---|
| `sim <fobIdHex> <A\|B\|C\|D>` | Injects a fake press, e.g. `sim 2b7c2 A`. It goes through exactly the same path as a real press, including the round logic. Use the master fob's ID to simulate the master, e.g. `sim 26732 C`. |
| `sim <fobIdHex> <bitsHex>` | Same, with a raw button code, e.g. `sim 2b7c2 8`. |
| `diag` | Shows how many unknown or invalid radio frames have been received (anything that isn't a 24-bit EV1527 frame). |

**Round control**

| Command | What it does |
|---|---|
| `banger start` | Same as the master pressing C |
| `banger reset` | Same as the master pressing D |
| `banger status` | Shows the phase, vote counts, seconds left, and minigame points |

**LED panel**

| Command | What it does |
|---|---|
| `led status` | Shows whether the panel is connected and what it's displaying |
| `led connect` | Reconnects and makes the panel follow the round again |
| `led test` | Shows a green test screen |
| `led banger` | Loops the win animation |
| `led stop` | Blanks the panel |
| `led disconnect` | Drops the Bluetooth connection |

`led test`, `led banger` and `led stop` take the panel off the round display. It goes back to following the round as soon as the round changes, or when you type `led connect`. If the connection drops, the hub retries automatically every few seconds.

## Button mapping

Measured on our fobs:

| Button | Code |
|---|---|
| A | `0x8` |
| B | `0x4` |
| C | `0x2` |
| D | `0x1` |

This mapping is hardcoded in `src/main.cpp` (`BUTTON_BITS`). If you use a different fob model, press each button, read the `bits=` value from the serial monitor, and update that table.

## Configuration

All settings live in `src/Config.h`:

| Setting | Default | Meaning |
|---|---|---|
| `RF_DATA_PIN` | `4` | GPIO connected to RXB6 DATA |
| `DEBOUNCE_WINDOW_MS` | `1000` | How long repeats of the same button are ignored |
| `MASTER_FOB_ID` | `0x26732` | Fob that starts (C) and resets (D) rounds |
| `LED_NAME` | `LED_BLE_2C40A1A1` | Bluetooth name of the panel |
| `LED_ADDRESS` | `b9:1f:2c:40:a1:a1` | Bluetooth address of the panel (lowercase) |
| `LED_SCAN_MS` | `10000` | How long each search for the panel lasts |

Round timings (30-second vote, 5-second countdown, max 20 players) are set at the top of `src/BangerRound.h`.

## Project layout

```
platformio.ini      build settings and libraries (rc-switch, NimBLE-Arduino)
src/
  main.cpp          serial commands, button mapping, connects radio, round and panel
  Config.h          pins, master fob, LED panel address, debounce window
  RfReceiver.*      background task that reads the radio and queues valid presses
  Debouncer.h       per-fob repeat filter
  FrameEvent.h      one decoded press
  BangerRound.h     round and minigame rules (plain C++, no Arduino code)
  LedPanel.*        background Bluetooth task that connects to the panel and sends screens
  Scoreboard.*      draws the scoreboard, minigame and result screens
  LedFrames.h       panel image format, plus the test and blank screens
  GameFrames.h      prebuilt images: ready, loss, draw, and the win animation
```

## Roadmap

From the original plan, not built yet:

- A/B/C/D multiple-choice questions (rounds are currently green vs red only)
- Giving each fob a player name, saved across reboots
- Runtime button calibration instead of a hardcoded table
- WiFi hotspot with a control page for phones and a big-screen display page
- CSV export of results
