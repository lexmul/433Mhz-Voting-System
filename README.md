# 433 MHz Voting System

A classroom voting hub: students vote with 4-button 433 MHz key fobs, and an ESP32-S3 receives and decodes the presses.

**Current status:** a serial-only test of the receiver. The hub decodes fob presses, filters out repeats, and prints every press over USB serial. There is no voting logic or web interface yet (see [Roadmap](#roadmap)).

## Hardware

| Part | Details |
|---|---|
| Hub | ESP32-S3-DevKitC-1 N16R8 |
| Receiver | RXB6 v2.0 superheterodyne, 433.92 MHz |
| Antenna | 17.3 cm straight wire on the RXB6 ANT pad |
| Fobs | 4-button EV1527 "learning code" remotes, 433.92 MHz, CR2032 |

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

## Getting started

### 1. Install PlatformIO

Either install the **PlatformIO IDE** extension in VS Code, or install the CLI with `pip install platformio`.

### 2. Connect the board

Plug the USB cable into the DevKitC port labelled **USB**, not the one labelled **UART**. The firmware prints over native USB, so the UART port only shows the chip's boot messages.

### 3. Build, upload and open the serial monitor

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

### 4. Check it works

After a reset you should see:

```
Voting hub RF test -- commands: sim <fobIdHex> <A|B|C|D|bitsHex> | diag
```

Press a button on a fob:

```
[  168058] RF  fob=0x2B7C2 bits=0x8 btn=A -> accepted
```

## Serial output

Each press prints one line:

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

**Debounce:** a fob repeats its code for as long as a button is held. Repeats of the same button from the same fob within 1 second are ignored. A *different* button from the same fob is always accepted, so a student can change their answer straight away.

## Serial commands

Type a command and press Enter. The monitor doesn't echo what you type, but the reply appears.

| Command | What it does |
|---|---|
| `sim <fobIdHex> <A\|B\|C\|D>` | Injects a fake press, e.g. `sim 2b7c2 A`. It goes through the same queue and debounce as a real press, so you can test without fobs. |
| `sim <fobIdHex> <bitsHex>` | Same, with a raw button code, e.g. `sim 2b7c2 8`. |
| `diag` | Shows how many unknown or invalid radio frames have been received (anything that isn't a 24-bit EV1527 frame). |

## Button mapping

Measured on the classroom fobs:

| Button | Code |
|---|---|
| A | `0x8` |
| B | `0x4` |
| C | `0x2` |
| D | `0x1` |

This mapping is hardcoded in `src/main.cpp` (`BUTTON_BITS`). If you use a different fob model, press each button, read the `bits=` value from the serial monitor, and update that table.

## Project layout

```
platformio.ini      build settings and libraries
src/
  main.cpp          serial commands, button mapping, output
  RfReceiver.*      background task that reads the radio and queues valid presses
  Debouncer.h       per-fob repeat filter
  FrameEvent.h      one decoded press
  Config.h          pin number, debounce window, expected frame format
```

## Roadmap

Planned, not built yet:

- Voting rounds: votes only count while a round is open; the last vote per seat counts
- Enrolling fobs to seat numbers, saved across reboots
- Runtime button calibration instead of a hardcoded table
- WiFi hotspot with a teacher page and a projector page that shows which seats have voted
- CSV export of results
