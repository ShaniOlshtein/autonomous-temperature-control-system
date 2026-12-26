# Report facts — code on branch `feature/estop-isr` (2026-12-11)

Source for the course submission report. Read-only extraction by the Lead from the current working tree (base commit `69ccbb6` plus the uncommitted E-stop changes). Every item gives `file:line` and a status:
- **Verified**: read in the code or in a build/tool output.
- **Assumed**: inferred, or a library default that was not read.
- **Unknown**: not determinable from the repo.
- **MISSING**: does not exist in the code.

"Verified" here means *read in the code*. It does NOT mean tested on the board. Board results are only the ones the human reported in `docs/test_plan.md` "Results log".

Firmware paths are relative to `cooking_temperature_control/`.

---

## 1. Infrastructure
| Item | Value | Source | Status |
|---|---|---|---|
| Project | Autonomous temperature controller for beer brewing/cooling; sketch `cooking_temperature_control` | `AGENTS.md` "Project"; sketch folder name | Verified |
| Repository | https://github.com/ShaniOlshtein/autonomous-temperature-control-system.git | `git remote -v` | Verified |
| Branch / base commit | `feature/estop-isr`, from `69ccbb6` (E-stop changes not committed yet) | `git log` | Verified |
| Board | LilyGO T-Display-S3 (ESP32-S3R8, 16 MB flash, 8 MB OPI PSRAM, ST7789 170x320, 8-bit parallel) | `docs/hardware.md` "Board" | Verified (from doc) |
| Build tool | arduino-cli 1.5.1 | `docs/dependencies.md:9` | Verified |
| ESP32 core | esp32:esp32 **3.3.11** | `docs/dependencies.md:8`; build-runner `core list` | Verified |
| TFT_eSPI | **2.5.43** (Setup206_LilyGo_T_Display_S3) | `docs/dependencies.md:11`; build-runner `lib list` | Verified |
| OneWire | **2.3.8** | `docs/dependencies.md:12`; build-runner `lib list` | Verified |
| DallasTemperature | **4.0.6** | `docs/dependencies.md:13`; build-runner `lib list` | Verified |
| Preferences (NVS) | bundled with core 3.3.11 | `docs/dependencies.md:14` | Verified |
| BLE (NimBLE host) | bundled with core 3.3.11 | `docs/dependencies.md:15` | Verified |
| FQBN | `esp32:esp32:esp32s3:UploadSpeed=921600,USBMode=hwcdc,CDCOnBoot=cdc,MSCOnBoot=default,DFUOnBoot=default,UploadMode=default,CPUFreq=240,FlashMode=qio,FlashSize=4M,PartitionScheme=default,DebugLevel=none,PSRAM=disabled,LoopCore=1,EventsCore=1,EraseFlash=none,JTAGAdapter=default,ZigbeeMode=default` | `sketch.yaml:4` | Verified |
| Board settings in words | ESP32S3 Dev Module, 240 MHz, QIO 80 MHz, 4 MB flash (Default 4MB with spiffs: 1.2 MB APP / 1.5 MB SPIFFS), PSRAM disabled, USB CDC on boot, Arduino and events on core 1, Core Debug None | `docs/decisions.md` decision 22, decision 23 (4 MB / no PSRAM until Stage 3 decides) | Verified |

## 2. Pin table (`pins.h`)
| GPIO | Name | Role | Direction | Connected part | Active level | Status |
|---|---|---|---|---|---|---|
| 38 | `LCD_BL` (`pins.h:12`) | Display backlight | Output | ST7789 backlight | HIGH = on (`display_ui.cpp:515-516`) | Verified (code) |
| 2 | `ADKEY_OUT_PIN` (`pins.h:13`) | Keyes ADKeyboard (resistor ladder, SW1-SW5) | Input, analog (ADC1_CH1, 11 dB) | ADKeyboard OUT | Value ranges (SW1 0-300 ... SW5 3001-3400, none >3400, `docs/hardware.md:138`) | Verified (code); SW1/SW2/SW5 ADC values never measured (open question G2); SW5 hardware fault (decision 70) |
| 3 | `TEMP_SENSOR_PIN` (`pins.h:14`) | OneWire bus, 2x DS18B20 (`TEMP_SENSOR_COUNT 2`, `pins.h:15`) | Bidirectional (open drain, 4.7k pull-up) | 2x DS18B20 | n/a (bus) | Verified (code + human bench); strapping-pin note in `docs/hardware.md` |
| 11 | `RELAY_HEATER_PIN` (`pins.h:23`) | The controlled relay, module CH2 (heater OR cooler) | Output | LaskaKit 2-ch relay module, IN2 | `RELAY_ACTIVE_LEVEL HIGH` (`pins.h:28`) | Verified (code); CONFIRMED by the human (decisions 62, 65) |
| 10 | `RELAY_COOLER_PIN` (`pins.h:24`) | Module CH1, unused, always inactive | Output | Relay module IN1 | Always `RELAY_INACTIVE_LEVEL` (`pins.h:29`, `safety.cpp:59`) | Verified (code) |
| 13 | `START_STOP_BUTTON_PIN` (`pins.h:34`) | External START/STOP push button | Input, `INPUT_PULLUP` (`input.cpp:397`) | Tactile button to GND | LOW = pressed (`pins.h:35`) | Verified (code); human bench test X-section |
| 14 | `ESTOP_BUTTON_PIN` (`pins.h:41`) | Software emergency stop (interrupt) | Input, `INPUT_PULLUP` + FALLING interrupt (`input.cpp:402-403`) | Onboard button S3 "KEY" (R3 100K pull-up, C14 100 nF) | LOW = pressed (`pins.h:42`) | **Assumed** until the human's board check E0 (decision 72) |
| 21 | `BUZZER_PIN` (`pins.h:47`) | Active buzzer via BC547 NPN low-side | Output | 5 V active buzzer | HIGH = buzzing (`pins.h:48`) | Verified (code); human bench (worklog 2026-12-08) |
| 39-42, 45-48; 5-9 | (TFT_eSPI Setup206, not in `pins.h`) | Display data D0-D7; RST, CS, DC, WR, RD | Output | ST7789 | — | Verified (`pins.h:6`, comment only) |
| 15, 4, 0 | reserved (`pins.h:8`) | Power-on, battery voltage, BOOT | — | board | — | Verified (comment) |

## 3. Parts and interfaces
| Part | Interface | Where | Status |
|---|---|---|---|
| ADKeyboard | **ADC** (one-shot `analogRead`, ADC1_CH1, 11 dB attenuation) | `input.cpp:147`, `input.cpp:395` | Verified |
| 2x DS18B20 | **OneWire** (bit-banged by OneWire 2.3.8, DallasTemperature 4.0.6) | `sensors.cpp:7`, `sensors.cpp:115`, `sensors.cpp:135` | Verified |
| Relay module (2 channels) | **GPIO** output (optocoupler inputs) | `safety.cpp:52`, `safety.cpp:59` | Verified |
| Buzzer | **GPIO** on/off (no PWM, no tone) | `buzzer.cpp:56` | Verified |
| START/STOP button | **GPIO** input, polled | `input.cpp:324` | Verified |
| E-stop button | **GPIO** input + interrupt | `input.cpp:403` | Verified (code) |
| Display ST7789 | **8-bit parallel** bus (TFT_eSPI Setup206). `SPI.h` is included (`display_ui.cpp:13`) but the display does not use SPI | `display_ui.cpp:13-14`; `AGENTS.md` | Verified |
| Backlight | **GPIO** HIGH, no PWM dimming | `display_ui.cpp:515-516` | Verified |
| Phone | **BLE** (bundled BLE library, NimBLE host) | `ble_service.cpp` | Verified |
| **PWM** | MISSING: nothing in the code uses PWM (`ledc*`/`analogWrite` not found) | grep over `*.cpp *.ino` | Verified (MISSING) |
| **UART** | `Serial` = **USB CDC** (`USBMode=hwcdc, CDCOnBoot=cdc`, `sketch.yaml:4`) on the native USB pins GPIO19/20 (`docs/hardware.md`), `Serial.begin(115200)` (`cooking_temperature_control.ino:37`); the baud value has no effect on USB CDC (general knowledge, Assumed). `Serial1`/`Serial2`/UART0 pins 43/44: MISSING (not used) | `.ino:37-38` | Verified |
| **I2C** | MISSING: no `Wire` use. GPIO17/18 are only reserved by convention (`docs/hardware.md`) | grep | Verified (MISSING) |
| **Real SPI** | MISSING: no SPI peripheral in use | grep | Verified (MISSING) |

## 4. State machines
The firmware has no single "system state" enum. The state is spread across modules (control-logic design), listed here.

### 4.1 Thermostat request (`thermostat.h:15-26`, enum `ThermostatRequest`)
States: `THERMOSTAT_OFF_NOW`, `THERMOSTAT_OFF`, `THERMOSTAT_HEAT_ON`, `THERMOSTAT_COOL_ON`. Re-computed every pass in `thermostatUpdate()` (`thermostat.cpp:20`). Initial value: see `thermostat.cpp` (static init, not quoted). Status: Unknown which literal; the effective start is OFF_NOW because cooking is inactive at boot (`thermostat.cpp:43-49`). Verified.

| Transition | Condition | Line |
|---|---|---|
| any → OFF_NOW | mode changed (HEAT↔COOL) in this pass | `thermostat.cpp:24-31` |
| any → OFF_NOW | not cooking, timer finished, sensor fault, or target/hysteresis NaN | `thermostat.cpp:43-49` |
| → HEAT_ON (HEAT) | avg ≤ target − heat hysteresis; kept inside the band | `thermostat.cpp:72-83` |
| → OFF (HEAT, "reached") | avg ≥ target | `thermostat.cpp:77-81` |
| → COOL_ON (COOL) | avg ≥ target + cool hysteresis; kept inside the band | `thermostat.cpp:87-98` |
| → OFF (COOL, "reached") | avg ≤ target | `thermostat.cpp:92-96` |

### 4.2 Relay (safety, `safety.cpp:212` `safetyUpdate()`; flag `relayOn`)
Initial state: OFF. `safetyInit()` (`safety.cpp:75`) drives both pins inactive, preset with `gpio_set_level` (`safety.cpp:62-72`). Verified.

| Transition | Condition | Line |
|---|---|---|
| ON → OFF at once | `fault` (sensor fault, over/under-temp lockout, wrong direction, hard limit, watchdog not armed, **E-stop latched**) | `safety.cpp:238-239`, `safety.cpp:249-252` |
| ON → OFF at once | mode changed / interlock (request for the other mode) | `safety.cpp:253-256` |
| ON → OFF at once | `THERMOSTAT_OFF_NOW` (STOP, timer end, setting) | `safety.cpp:257-260` |
| ON → OFF | `THERMOSTAT_OFF` and ON ≥ `SAFETY_MIN_ON_MS` | `safety.cpp:261-264` |
| OFF → ON | no fault, ON request matches the mode, valid avg, OFF ≥ `SAFETY_MIN_OFF_MS` (HEAT) / `SAFETY_MIN_OFF_COOL_MS` (COOL) | `safety.cpp:267-274` |
| any → OFF + E-stop latch | E-stop request taken (start of loop, and again right before the relay decision) | `safety.cpp:327-350`, called at `safety.cpp:231` and `cooking_temperature_control.ino:50` |

### 4.3 Latched fault states (safety; booleans, `safety.cpp:40-46`)
| Fault | Set | Cleared |
|---|---|---|
| Over-temperature lockout | hottest ≥ 105.0 °C (`safety.cpp:151-158`) | not cooking AND hottest < 100.0 °C (`safety.cpp:159-164`) |
| Under-temperature lockout | coldest ≤ −10.0 °C (`safety.cpp:168-175`) | not cooking AND coldest > −5.0 °C (`safety.cpp:176-181`) |
| Wrong direction | relay ON ≥ 10 min and avg moved ≥ 1.0 °C the wrong way (`safety.cpp:191-206`) | cooking stopped (`safety.cpp:184-188`) |
| Software E-stop | ISR request taken (`safety.cpp:341`) | SW1 held 3 s → `safetyEstopRelease()` (`safety.cpp:362-377`, `input.cpp` SW1 handling) |

### 4.4 Cooking / timer (`timer.cpp:15-16`: `cookingActive`, `timerFinished`; initial `false`)
- Manual START: `cookingStartManual()` (`cooking.cpp:9`). Refused with `COOKING_BUSY` while the E-stop is latched or a program runs.
- STOP: `cookingStop()` (`cooking.cpp:31`).
- Timer reaches 0 while armed: cooking off and `timerFinished` (`timer.cpp:93-99`).
- START at 00:00 = no-timer run (`timer.cpp:57-60`, `timer.cpp:75-78`).
- Enum `CookingResult` (`cooking.h:8`): `COOKING_OK`, `COOKING_BUSY`, `COOKING_NO_PROGRAM`.

Status: Verified.

### 4.5 Program runner (`program.cpp:13-15`: `running`, `holding`, `finished`; initial `false`)
| Transition | Condition | Line |
|---|---|---|
| idle → running | `programStart()` via `cookingStartProgram()` | `program.cpp:49-66`, `cooking.cpp:38` |
| running → stopped | cooking stopped elsewhere | `program.cpp:97-104` |
| running → stopped + cooking off | stored program changed | `program.cpp:106-114` |
| ramp → holding | HEAT avg ≥ step target − hyst / COOL avg ≤ step target + hyst | `program.cpp:118-134` |
| holding → next step | hold time elapsed, more steps | `program.cpp:138-146` |
| holding → finished + cooking off | last step hold elapsed | `program.cpp:147-155` |

### 4.6 Buzzer (`buzzer.cpp:29-34`, enum `BuzzerState`)
States `BUZZER_IDLE` (initial, `buzzer.cpp:36`), `BUZZER_ALARM` (`buzzer.cpp:62`), `BUZZER_BEEP` (`buzzer.cpp:160`). Back to IDLE at `buzzer.cpp:174`, `186`, `202` (silence). Verified.

### 4.7 Display selection (`display_ui.h:12-19`, enum `SelectionField`)
`TIMER_POWER`, `TIMER_VALUE`, `TARGET_VALUE`, `TARGET_MODE`. This is a UI cursor, not a control state. Verified.

## 5. Periodic tasks (single Arduino loop task, no own FreeRTOS tasks)
| Task | Period | Source | Status |
|---|---|---|---|
| Sensor request | every 2000 ms (`SENSOR_REQUEST_PERIOD_MS`) | `sensors.cpp:17`, `sensors.cpp:197-199` | Verified |
| Sensor read | 750 ms after the request (`SENSOR_CONVERSION_MS`) | `sensors.cpp:16`, `sensors.cpp:126` | Verified |
| Display render | at most every 200 ms (`RENDER_INTERVAL_MS`) or on request | `display_ui.cpp:52`, `display_ui.cpp:616` | Verified |
| Fault text rotation | 1500 ms | `display_ui.cpp:54` | Verified |
| Button scan | every loop() pass (no fixed period); ADKeyboard debounce 35 ms, ext button 40 ms | `input.cpp:32`, `input.cpp:61`; `.ino:51` | Verified |
| Control loop (thermostat + safety) | every loop() pass (no fixed period; `delay()` not used) | `.ino:58-59` | Verified |
| Timer tick | 1000 ms | `timer.cpp:84-88` | Verified |
| BLE Live build / notify | build every 250 ms, notify at least every 1000 ms | `ble_service.cpp:127-128` | Verified |
| BLE advertising check | 2000 ms | `ble_service.cpp:130` | Verified |
| NVS save | 5000 ms after the last change | `config_store.h:101` | Verified |
| Task watchdog | 5 s timeout | `safety.h:80`, sdkconfig `CONFIG_ESP_TASK_WDT_TIMEOUT_S=5` (line 2231) | Verified |

## 6. UART protocol
- **Serial input / commands: MISSING.** There is no `Serial.read`/`available`/`parse*` anywhere (grep over `*.cpp *.ino`). So there are no UART commands, no validation, no reply to a bad command, no input buffer and no buffer check. Status: Verified (MISSING).
- **Serial output** is a debug log only, with no fixed protocol:
  - Status line, printed only when the status bits change: `STATUS 0x%04X: s1Fault=.. s2Fault=.. diffWarn=.. stale=.. overTemp=.. underTemp=.. wrongDir=.. heat=.. cool=.. mode=HEAT|COOL running=.. timerFinished=.. progRunning=.. progFinished=.. request=..` (`safety.cpp:281-300`).
  - Relay lines: `safety.cpp:133`.
  - E-stop: `ESTOP response: <N> us ...` (`safety.cpp:345`) and `ESTOP released: ...` (`safety.cpp:376`).
  - Writes never block: `Serial.setTxTimeoutMs(0)` (`.ino:38`).
- **The command interface that does exist is BLE**, not UART (`docs/ble_spec.md` section 8; `ble_service.cpp`):
  - Commands (Command characteristic, 1 byte): 1 START, 2 STOP, 3 RESET TO DEFAULTS, 4 START PROGRAM, 5 CLEAR PROGRAM. Any other code → 4 BAD_VALUE (`docs/ble_spec.md:121-128`).
  - Validation: wrong length → 3 BAD_LENGTH; bad value → 4 BAD_VALUE; range checks only in `config_store` → 1 OUT_OF_RANGE (`docs/ble_spec.md:67-68`); an encrypted, bonded link is required (5 NOT_BONDED); rate limit of 4 writes/s (`ble_service.cpp:123`).
  - Input buffer: `kWriteMaxLen = 64` bytes per write (`ble_service.cpp:109`); a longer write is flagged `kWfTooLong` and not copied (`ble_service.cpp:302-304`), then answered BAD_LENGTH. The write queue holds 16 entries (`ble_service.cpp:120`, check at `ble_service.cpp:320`).
  - Valid example: write `01` to Command → Event `07-00-01-01-xx` (id 7, OK, source BLE, command 1).
  - Rejected examples: write `09` → Event `07-04-01-09-xx` (BAD_VALUE). Write `01` while the E-stop is latched → `07-07-01-01-xx` (BUSY). (Event format: `docs/ble_spec.md:133-142`; exact bytes Assumed from the spec, not captured on the board.)

## 7. Interrupt (software E-stop)
| Item | Value | Source | Status |
|---|---|---|---|
| Pin / edge | GPIO14 (`ESTOP_BUTTON_PIN`), `INPUT_PULLUP`, **FALLING** | `pins.h:41`, `input.cpp:402-403` | Verified (code); wiring Assumed (E0) |
| ISR | `static void IRAM_ATTR estopIsr()` | `input.cpp:97` | Verified |
| Shared variables | `volatile bool s_estopRequested`, `volatile uint32_t s_estopIsrMicros`, `volatile bool s_estopEdgeSeen`, `volatile uint32_t s_estopLastEdgeMicros` | `input.cpp:84-87` | Verified |
| Protection | dedicated `portMUX_TYPE s_estopMux` (`input.cpp:82`); ISR uses `portENTER_CRITICAL_ISR`/`portEXIT_CRITICAL_ISR` (`input.cpp:99`); loop uses `portENTER_CRITICAL` in `inputTakeEstopRequest()` (`input.cpp:406-411`). The two BLE muxes (`ble_service.cpp:163`, `185`) are not reused (unrelated data) | as listed | Verified |
| Debounce | 50 ms since the last accepted edge, `ESTOP_DEBOUNCE_US = 50000` (wrap-safe uint32) | `input.cpp:76`, `input.cpp:101` | Verified |
| ISR does | critical section, `micros()`, 50 ms filter, set flag + stamp (keeps the first stamp while a request is pending). No Serial, delay or allocation | `input.cpp:97-112` | Verified (code); qa-safety review |
| Loop does | `safetyEstopUpdate()` first in loop (`.ino:50`) and the same routine again inside `safetyUpdate()` right before the relay decision (`safety.cpp:231`). It takes the request, writes `RELAY_INACTIVE_LEVEL` to the relay pin, takes `micros()`, does the bookkeeping, latches, calls `cookingStop()` and prints `ESTOP response: N us` | `safety.cpp:311-350` | Verified (code) |
| Release | SW1 held 3 s (`ESTOP_RELEASE_HOLD_MS`, `input.cpp:78`) → `safetyEstopRelease()`: IDLE, relay OFF, no start | `safety.cpp:362-377` | Verified (code) |
| Core limitation | `CONFIG_ARDUINO_ISR_IRAM` not set → the ISR is deferred during flash writes (NVS) | `esp32s3-libs/3.3.11/sdkconfig:631` | Verified |
| Worst-case loop() blocking (estimate by reading) | DS18B20 request about 2 ms; reading 2 sensors about 23 ms once every 2 s; display render 5-12 ms, full redraw + render up to about 25 ms; NVS save a few ms, page erase tens of ms (theoretical few hundred); BLE unknown (< a few ms); Serial non-blocking. Typical worst pass about 25-50 ms; with an NVS erase, tens to hundreds of ms; over 5 s → watchdog reboot | `docs/worklog.md` 2026-12-11 entry | **Assumed** (sensor timings Verified-by-reading; display/NVS/BLE Assumed/Unknown) |
| Measured response time | not yet measured (bench E7) | `docs/test_plan.md` E7 | Unknown |

## 8. Safety and faults
| Constant | Value | Source |
|---|---|---|
| Hard max | 105.0 °C (hottest sensor, both modes) | `safety.h:24` |
| Over-temp release margin | 5.0 °C | `safety.h:29` |
| Hard min | −10.0 °C (coldest sensor, both modes) | `safety.h:35` |
| Under-temp release margin | 5.0 °C | `safety.h:40` |
| Min ON | 30 000 ms | `safety.h:46` |
| Min OFF (HEAT) | 30 000 ms | `safety.h:51` |
| Min OFF (COOL) | 300 000 ms | `safety.h:56` |
| Wrong direction | 600 000 ms / 1.0 °C | `safety.h:63-64` |
| Sensor stale | 10 000 ms | `safety.h:73` |
| Sensor difference warning (not a fault) | 20.0 °C | `safety.h:69` |
| Watchdog | 5 s | `safety.h:80` |

All constants Verified (code).

| Fault | Relay | Recovery | Source |
|---|---|---|---|
| Sensor fault / no valid reading / stale | OFF at once | automatic when readings are valid again (after min OFF) | `safety.cpp:236-239`; `sensors.cpp` |
| Over-temperature (≥ 105 °C) | OFF, latched | STOP and hottest < 100 °C | `safety.cpp:151-164` |
| Under-temperature (≤ −10 °C) | OFF, latched | STOP and coldest > −5 °C | `safety.cpp:168-181` |
| Wrong direction | OFF, latched | STOP | `safety.cpp:184-206` |
| Watchdog not armed | OFF until reboot | reboot | `safety.cpp:103`, `safety.cpp:238` |
| Hung loop | watchdog reset → boot with relays OFF | automatic reboot | `safety.cpp:90-104`, `safety.h:80` |
| Software E-stop | OFF at once, latched, every START refused | SW1 held 3 s → IDLE; then a normal START | `safety.cpp:311-377`, `cooking.cpp:9`, `cooking.cpp:38` |
| Sensor difference > 20 °C | no effect (warning on BLE only) | — | `safety.h:69`, decision 67 |
| Mode change while ON | OFF at once | automatic | `safety.cpp:246`, `safety.cpp:253-256` |

Heater and cooler are never ON together: CH1 is always inactive (`safety.cpp:57-60`, re-asserted every pass at `safety.cpp:277-278`). Verified (code).

## 9. Buffer limits and bit operations
**Buffers:**
| Buffer | Size | Check | Source |
|---|---|---|---|
| BLE write entry | 64 bytes (`kWriteMaxLen`) | `len > kWriteMaxLen` → flag, not copied | `ble_service.cpp:109`, `ble_service.cpp:302` |
| BLE write queue | 16 entries | `s_queueCount < kWriteQueueLen` | `ble_service.cpp:120`, `ble_service.cpp:320` |
| BLE event queue | 16 entries | `s_eventCount >= kEventQueueLen` → drop | `ble_service.cpp:121`, `ble_service.cpp:526` |
| BLE Live payload | 20 bytes | fixed | `ble_service.cpp:111` |
| Program blob (NVS / BLE) | 1 + 6 × 10 = 61 bytes | `static_assert(kProgramMaxLen <= kWriteMaxLen)` | `ble_service.cpp:106-110`, `config_store.cpp:27-28` |
| Display text buffers | `char buf[...]` with `snprintf`-style formatting | `display_ui.cpp:94`, `display_ui.cpp:113` | Verified (signatures; sizes not listed here) |
| BLE device name | `char name[16]` | — | `ble_service.cpp:1058` |
| Buzzer per-bit re-arm table | `unsigned long faultClearSince[16]` | — | `buzzer.cpp:42` |

**Bit operations:**
- Status bits: `uint16_t` masks `1u << n` (`safety.h:91-103`); test with `status & MASK` (`safety.cpp:286-298`); buzzer fault mask (`buzzer.cpp:25-27`).
- Little-endian packing for BLE: `p[0] = v & 0xFF; p[1] = v >> 8` (`ble_service.cpp:234-242`); unpacking `p[0] | (p[1] << 8) ...` (`ble_service.cpp:248`, `ble_service.cpp:253`).
- Flags: `e.flags |= kWfTooLong` (`ble_service.cpp:304`).

**HAL → register/hardware example:** `initRelayPin()` (`safety.cpp:62-72`).
- It calls the ESP-IDF HAL function `gpio_set_level((gpio_num_t)pin, RELAY_INACTIVE_LEVEL)` before `pinMode(pin, OUTPUT)`.
- The comment in `safety.cpp:64-69` explains why: in core 3.3.11 `digitalWrite()` does nothing before `pinMode()`. `gpio_set_level` writes the GPIO output register (GPIO_OUT_W1TS/W1TC on the ESP32-S3; general knowledge, **Assumed**, IDF source not in the repo). So the output latch already holds "OFF" when `pinMode` enables the output driver, and the relay cannot glitch ON at boot.
- The same pattern is used for the buzzer (`buzzer.cpp:69-73`).
- Direct register access (`REG_WRITE`, `GPIO.out_w1ts`): MISSING.

## 10. Memory
- **Build output:** see section 10a at the end of this file (filled from build-runner's compile report of this code; no extra build was run for this read-only task).
- **Task stacks** (core 3.3.11 esp32s3 sdkconfig, `C:/Users/s0533/AppData/Local/Arduino15/packages/esp32/tools/esp32s3-libs/3.3.11/sdkconfig`):
  - Arduino loop task 8192 bytes (`CONFIG_ARDUINO_LOOP_STACK_SIZE`, line 614);
  - NimBLE host task 5120 bytes (line 1060);
  - main task 4096 bytes (line 2207);
  - FreeRTOS timer task 3120 bytes (line 2441).

  Status: Verified (config values). The firmware creates no tasks of its own (`xTaskCreate`: MISSING). Stack high-water marks are not measured (MISSING).
- **Heap:**
  - The project code has no `malloc`/`new` (grep). Status: Verified.
  - Heap users are the libraries. TFT_eSPI sprites: 3 × `createSprite(104, 127)` (`display_ui.cpp:525-527`; 104 = 320/3 − 2, 127 = 170 − 43). At the default 16-bit colour depth (no `setColorDepth` call; default **Assumed**) that is about 3 × 26 416 = **79 248 bytes**. The BLE stack also uses heap (size Unknown).
  - Free heap at runtime is not printed (`ESP.getFreeHeap`: MISSING).
- **Load/consumption decisions in the code:**
  - Display rendered at most every 200 ms, and the static UI only redrawn on change (`display_ui.cpp:50-52`, `display_ui.cpp:616`).
  - Sensors are read asynchronously every 2 s instead of a blocking 750 ms wait (`sensors.cpp:16-17`).
  - The STATUS line is printed only when the bits change (`safety.cpp:281-283`).
  - USB-CDC writes never block (`.ino:38`, decision 37).
  - The NVS save is deferred 5 s after the last change, to limit flash wear (`config_store.h:101`).
  - Backlight: always on, no dimming (MISSING as a power-saving measure).
  - PSRAM disabled and 4 MB flash layout (decision 23).

## 11. Firmware structure
| Module | Files | Includes (calls) | Touches hardware directly (HAL boundary) |
|---|---|---|---|
| Main | `cooking_temperature_control.ino` | safety, config_store, display_ui, input, sensors, timer, program, thermostat, ble_service, buzzer | `Serial` only |
| Safety (relays, watchdog, E-stop latch) | `safety.h/.cpp` | pins, sensors, thermostat, timer, program, config_store, cooking, input | **Yes**: relay GPIO (`gpio_set_level`, `pinMode`, `digitalWrite`), task watchdog (`enableLoopWDT`, `esp_task_wdt_status`) |
| Input (ADKeyboard, ext button, E-stop ISR) | `input.h/.cpp` | pins, display_ui, timer, config_store, cooking, program, buzzer, safety | **Yes**: ADC, GPIO read, `attachInterrupt` |
| Sensors | `sensors.h/.cpp` | pins, safety; OneWire, DallasTemperature | **Yes**: OneWire bus |
| Display | `display_ui.h/.cpp` | pins, timer, config_store, sensors, safety, program, ble_service, thermostat; TFT_eSPI | **Yes**: parallel display bus, backlight GPIO |
| Buzzer | `buzzer.h/.cpp` | pins, safety, timer, thermostat, program | **Yes**: GPIO21 |
| BLE | `ble_service.h/.cpp` | config_store, cooking, safety, sensors, timer, program | **Yes**: radio (BLE library) |
| Config store (settings, NVS) | `config_store.h/.cpp` | — (Preferences) | **Yes**: flash (NVS) |
| Thermostat | `thermostat.h/.cpp` | config_store, sensors, timer, program, safety | No |
| Timer | `timer.h/.cpp` | config_store, program | No |
| Program runner | `program.h/.cpp` | config_store, sensors, timer | No |
| Cooking (START/STOP path) | `cooking.h/.cpp` | timer, program, safety | No |
| Pins | `pins.h` | — | (definitions only) |

Call order every pass: `.ino:50-62`. Status: Verified (from `#include` lines and `.ino`; "calls" means includes, not a full call graph).

## 12. Test plan (`docs/test_plan.md`) — IDs only, no results
| Section | IDs |
|---|---|
| Stage 0 — module split | 1-15 |
| Toolchain (first arduino-cli upload) | 1-9 |
| fix/adkey-sw3-threshold (SW3/SW4 boundary) | 1-8 |
| fix/adkey-sw3-threshold (USB-CDC stall) | 1-8 |
| fix/skip-hidden-timer-field | 1-10 |
| Stage 1 — relay control, hysteresis, fail-safe | 1-20 |
| Stage 2 — settings in NVS, timer, program runner | 1-17 |
| Stage 3 — BLE (nRF Connect) | (steps not numbered in the file) |
| Stage 4 — display update | 1-17, R1-R6 |
| External START/STOP button | X1-X11 |
| Cooling mode | K1-K22 |
| Alerts, timer and blink | A1-A28 |
| Sensor average and per-sensor BLE | D1-D10 |
| Software emergency stop (GPIO14) | E0, E1-E6, E6a-E6e, E7 (10-press response time: min/mean/max) |

## 13. Known limitations
1. `CONFIG_ARDUINO_ISR_IRAM` is not set in core 3.3.11 (`sdkconfig:631`). The GPIO interrupt is deferred during flash writes; the E-stop timestamp is then late, and the measured N under-reports. Verified.
2. ADKeyboard **SW5** does not register: a known hardware fault (decision 70, open question G1). START/STOP is available on the GPIO13 button. Verified (human report).
3. The E-stop is a **software stop, not a certified emergency stop**. An independent hardware mains cut-off remains required (decision 69, `safety.h` comment). It also depends on the firmware running: a hung loop falls back to the 5 s watchdog. Verified (design).
4. The E-stop latch is RAM only: a reset clears it (the relay is OFF and cooking stopped after boot) (decision 69). Verified (design).
5. The measured response time N excludes the button-to-ISR delay and the relay's mechanical release; it is a lower bound (qa-safety finding 1). Verified (analysis).
6. The GPIO14 wiring (KEY → GPIO14, active LOW) is Assumed until bench E0 (decision 72).
7. A press within about 50 ms of a micros() wrap multiple (every 71.6 min) can be filtered (probability about 1e-5) (qa finding 6). If `attachInterrupt` fails, it fails silently (Core Debug None) (qa finding 5).
8. Residual window (qa re-review finding 1): a press arriving in the few microseconds between the second take in `safetyUpdate()` (`safety.cpp:230`) and an OFF→ON switch (`safety.cpp:272`) can leave the relay ON for one loop() pass (~25-50 ms, Assumed). Reduced, not zero. Verified (analysis).
9. Display, NVS and BLE timing are not measured; the loop() worst case is an estimate (section 7).

## 14. Use of AI
- **Setup:** Claude Code with one Lead session and owner subagents defined in `.claude/agents/`. File ownership and rules are in `AGENTS.md` (ownership table), `CLAUDE.md` (Lead workflow).
- **Roles:**
  - **Lead:** talks to the human, plans, owns the docs/memory files.
  - **hardware-pins:** `pins.h`, `docs/hardware.md`.
  - **control-logic:** thermostat, safety, sensors, timer, program, cooking, buzzer, `.ino`.
  - **display-ui:** display, buttons, ISR.
  - **config-store:** settings, NVS.
  - **ble-service:** BLE, `docs/ble_spec.md`.
  - **build-runner:** the only one that compiles and uploads.
  - **qa-safety:** read-only reviewer with veto.
  - **git-release:** git only.
- **How the results were verified:**
  1. **Contracts first:** `pins.h`, `safety.h`, `config_store.h`, `ble_spec.md` changes are approved by the human before any code (e.g. decision 72).
  2. **Compile:** only build-runner, via `tools/build.ps1`. "Compiled" is written only with exit code 0, the size lines and the first error lines quoted (`AGENTS.md` rule 4).
  3. **qa-safety review** by reading, against the safety invariants, before every upload (e.g. the E-stop review found 8 items; finding 3 led to a code fix, decision 73).
  4. **Upload** only with the human's approval each time (decision 26).
  5. **Bench test by the human** without the heater (relay LED only) before every commit (`CLAUDE.md` step 11). Only the human's reports count as "tested" (`docs/test_plan.md` "Results log").
  6. Every decision is recorded in `docs/decisions.md`, every task in `docs/worklog.md`, and every agent report ends with Verified / Assumed / Unknown.
- **Limits:**
  - AI agents cannot certify mains wiring.
  - Hardware facts must come from repo files or datasheets. Example: the GPIO14 wiring was extracted from the official LilyGO schematic and is still Assumed until the board check.
  - One exception to the bench-before-commit rule was approved explicitly (decision 71).

---

## 10a. Build output (Flash / RAM)
From build-runner's compile of this exact working tree (including the decision 73 fix). Command `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1` → `arduino-cli compile --warnings all --build-path ... cooking_temperature_control`. Exit code **0**, no errors, no project-file warnings (incremental build: files served from the build cache may not show their warnings). Verbatim:
```
Sketch uses 680677 bytes (51%) of program storage space. Maximum is 1310720 bytes.
Global variables use 37272 bytes (11%) of dynamic memory, leaving 290408 bytes for local variables. Maximum is 327680 bytes.
```
Status: Verified (build output). "Maximum 1310720" = the 1.2 MB APP partition of the 4 MB layout (decision 22); "dynamic memory" = static RAM (globals), not the heap.
