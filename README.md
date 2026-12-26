# Autonomous Temperature Controller (ESP32-S3)

**Submitted by:** Shani Olshtein (solo submission)

An autonomous heat/cool temperature controller for beer brewing, built on a LilyGO T-Display-S3.
Two DS18B20 sensors measure the temperature; the firmware switches one relay (heater **or** cooler)
with hysteresis and minimum on/off times, shows the state on the built-in TFT, sounds a buzzer on
alerts and faults, and is controlled from an ADKeyboard, an external START/STOP button, a
**software emergency stop on a GPIO interrupt**, and **text commands over UART** (USB serial).

> **Safety note.** The E-stop is a *software* stop, not a certified emergency stop. Every test in
> this project was done with the relay LED only (no mains load). Mains wiring needs a licensed
> person, a fuse, an RCD and an independent thermal cut-off.

## Project goal
Keep a liquid at a target temperature (HEAT or COOL mode) for a set time, safely and without a
person watching:
- Control on the **average** of two sensors with hysteresis (HEAT: ON at `T <= target - hyst`,
  OFF at `T >= target`; COOL mirrored).
- **Fail-safe**: relay OFF at boot, on any sensor fault, over/under-temperature (105 °C / -10 °C,
  compile-time constants), wrong-direction fault, E-stop, or a hung loop (5 s watchdog).
- Responsive UI: nothing in the control path blocks (`millis()` timing, asynchronous sensor reads).

BLE (phone) support is present in the firmware as **infrastructure** (`ble_service.*`,
`docs/ble_spec.md`) and will be completed later; it is not part of this submission.

## Components
| Part | Qty | Connection |
|---|---|---|
| LilyGO T-Display-S3 (ESP32-S3R8, ST7789 170x320 8-bit parallel TFT) | 1 | — |
| DS18B20 temperature sensor | 2 | OneWire on GPIO3, 4.7 kΩ pull-up to 3.3 V |
| Keyes ADKeyboard (5-key resistor ladder) | 1 | Analog GPIO2 (ADC1_CH1, 11 dB) |
| LaskaKit 2-channel 5 V relay module (optocoupler, jumper H = active HIGH) | 1 | CH2 → GPIO11 (controlled relay); CH1 → GPIO10 (unused, always OFF); DC+ 5 V, DC- and input COM → GND |
| Tactile push button (START/STOP) | 1 | GPIO13 → button → GND (internal pull-up, active LOW) |
| Onboard button "KEY" (software E-stop) | — | GPIO14 (onboard 100 kΩ pull-up, 100 nF), FALLING-edge interrupt |
| Active 5 V buzzer + BC547 NPN + ~1 kΩ base resistor + 100 kΩ base pull-down | 1 | GPIO21 → base; buzzer between 5 V and collector |

Full pin map: [`cooking_temperature_control/pins.h`](cooking_temperature_control/pins.h) (single source of
truth) and [`docs/hardware.md`](docs/hardware.md). Display pins come from TFT_eSPI Setup206 (copy in
[`tft_setup/`](tft_setup/)).

| GPIO | Function |
|---|---|
| 2 | ADKeyboard (ADC) |
| 3 | OneWire bus, 2x DS18B20 |
| 10 / 11 | Relay CH1 (unused) / CH2 (controlled) |
| 13 | START/STOP button |
| 14 | E-stop (interrupt) |
| 21 | Buzzer |
| 38 | Display backlight |
| 5-9, 39-42, 45-48 | Display bus (TFT_eSPI Setup206) |
| USB (19/20) | UART over native USB CDC (`Serial`) |

## Libraries and toolchain (exact versions used)
| Item | Version |
|---|---|
| arduino-cli | 1.5.1 (Arduino IDE 1.8.19 also works) |
| ESP32 core `esp32:esp32` | **3.3.11** (newer cores may break TFT_eSPI) |
| TFT_eSPI | 2.5.43, with `User_Setup_Select.h` selecting `Setup206_LilyGo_T_Display_S3.h` |
| OneWire | 2.3.8 |
| DallasTemperature | 4.0.6 |
| Preferences (NVS), BLE | bundled with core 3.3.11 |

Board settings are locked in [`cooking_temperature_control/sketch.yaml`](cooking_temperature_control/sketch.yaml):
ESP32S3 Dev Module, 240 MHz, QIO, 4 MB flash (default partition), PSRAM disabled,
**USB CDC on boot enabled**, Arduino loop on core 1.

## Build, upload and run
1. Install the ESP32 core 3.3.11 and the three libraries above (Boards Manager / Library Manager).
2. In the TFT_eSPI library folder, edit `User_Setup_Select.h` so that only
   `#include <User_Setups/Setup206_LilyGo_T_Display_S3.h>` is active (must match `tft_setup/`).
3. **Compile** (Windows, from the repo root):
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
   ```
   The script checks the core version and the TFT setup, then runs
   `arduino-cli compile --warnings all` with the FQBN from `sketch.yaml`.
   Or open `cooking_temperature_control/cooking_temperature_control.ino` in the Arduino IDE with the
   settings above and press Verify. In VS Code: *Terminal → Run Build Task*.
4. **Upload**: find the port with `arduino-cli board list`, then
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\upload.ps1 -Port COMxx
   ```
5. **Run**: open a serial terminal on the same port (any baud; USB CDC), line ending *Newline*:
   Arduino IDE Serial Monitor, or `arduino-cli monitor -p COMxx --config baudrate=115200`.

## Operation
**Buttons (ADKeyboard):** SW4 / SW1 move the selection (timer ON/OFF → timer value → target →
HEAT/COOL); SW2 / SW3 decrease / increase (hold = fast steps). The external button on GPIO13
starts (short press) and stops (long press) cooking. While cooking the background is green.
START with the timer at 00:00 runs without a time limit.

**E-stop:** press the onboard KEY button (GPIO14). The relay goes OFF at once, the screen shows
`STOP`, every START is refused, and the serial log prints `ESTOP response: N us`. Release by holding
SW1 for 3 s; then START again normally.

**UART commands** (full contract in [`docs/uart_spec.md`](docs/uart_spec.md)):
```
HELP                 list commands
STATUS               one status line now
START | STOP         start / stop cooking
TARGET <C>           e.g. TARGET 45.5   (range -5.0..100.0, else ERR OUT_OF_RANGE)
MODE HEAT|COOL
REPORT ON|OFF        periodic STATUS line every 2 s (default ON)
```
Every reply starts with `OK` or `ERR` (`ERR UNKNOWN`, `ERR BAD_ARG`, `ERR OUT_OF_RANGE`, `ERR BUSY`,
`ERR TOO_LONG` for a line over 63 characters).

## Firmware structure
`setup()` / `loop()` in the `.ino` only call each module's `init` / `update`, in a fixed order
(no `delay()`, no own FreeRTOS tasks):

| Module | Responsibility |
|---|---|
| `safety.*` | the only module that drives the relay; hard limits, lockouts, min ON/OFF, watchdog, E-stop latch |
| `sensors.*` | non-blocking DS18B20 reads (request, read 750 ms later, every 2 s), fault and stale detection |
| `thermostat.*` | HEAT/COOL hysteresis decision (requests only) |
| `timer.*`, `cooking.*`, `program.*` | cooking state, countdown, one START/STOP path, step programs |
| `config_store.*` | all settings, range validation, deferred NVS save (5 s after the last change) |
| `input.*` | ADKeyboard, START/STOP button, E-stop ISR |
| `serial_cmd.*` | UART command parser and status report |
| `display_ui.*` | TFT sprites, rendering at most every 200 ms |
| `buzzer.*` | alarms and beeps |
| `ble_service.*` | BLE infrastructure (future work) |

Design documents: [`docs/architecture.md`](docs/architecture.md), decisions log
[`docs/decisions.md`](docs/decisions.md), tests [`docs/test_plan.md`](docs/test_plan.md), course report
[`docs/report/`](docs/report/).

## Known limitations
- The E-stop is software only; a hung loop falls back to the 5 s watchdog (relay OFF after reset).
- Measured E-stop time excludes the button-to-ISR delay and the relay's mechanical release (lower bound).
- ADKeyboard SW5 does not register on the available boards (hardware fault); START/STOP is on GPIO13.
- BLE is infrastructure only in this version.
