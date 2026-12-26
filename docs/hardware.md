# Hardware reference (source of truth for pins)

Sources: official LilyGO repo `Xinyuan-LilyGO/T-Display-S3` (`examples/*/pin_config.h`, `image/T-DISPLAY-S3.jpg`, `platformio.ini`, README, `schematic/T_Display_S3.pdf` dated 4/29/2024) and TFT_eSPI `User_Setups/Setup206_LilyGo_T_Display_S3.h`.
Rows marked **(general ESP32-S3 knowledge)** are NOT from the LilyGO files: verify them against the Espressif datasheet before relying on them. Anything not listed here is unknown.

## Board
- LilyGO T-Display-S3: ESP32-S3R8 (16MB flash, 8MB OPI PSRAM), 1.9" ST7789 170x320, **8-bit parallel** display, USB-C native USB, BLE 5 + WiFi.
- Arduino settings (official LilyGO README): USB CDC On Boot = Enabled, Flash Mode QIO 80MHz, Partition "16M Flash (3M APP/9.9MB FATFS)", PSRAM = OPI PSRAM, Upload Mode = UART0/Hardware CDC, Core Debug Level None.
- Official note: Arduino IDE above 2.0.14 and newer ESP32 cores may break TFT_eSPI (TFT_eSPI issue #3329). Record the working versions in `docs/dependencies.md`.
- If CDC On Boot is disabled, Serial moves to GPIO43/44.
- The display is configured by TFT_eSPI `Setup206_LilyGo_T_Display_S3.h`, selected in `User_Setup_Select.h`. Both live outside this repo (see open question about reproducible builds). `pins.h` does not define display macros.

## Pins used by the board — NEVER use for anything else
| GPIO | Function | Source |
|---|---|---|
| 38 | LCD backlight (the sketch drives it as `LCD_BL`) | LilyGO |
| 39,40,41,42,45,46,47,48 | LCD data D0..D7 | LilyGO |
| 5,6,7,8,9 | LCD RST, CS, DC, WR, RD | LilyGO |
| 15 | LCD/board power-on enable | LilyGO |
| 4 | Battery voltage measurement (LCD_BAT_VOLT) | LilyGO |
| 0 | BOOT button (strapping) | LilyGO |
| 14 | Second onboard button (S3 KEY); used as the software emergency stop input (`ESTOP_BUTTON_PIN`, decision 69) | LilyGO |
| 19, 20 | Native USB D-/D+ (not on the header) | general ESP32-S3 knowledge |
| 26–37 | Internal flash / octal PSRAM | general ESP32-S3 knowledge |

## Broken out on the headers (candidates)
| GPIO | Notes from the official pinmap | Status in the project |
|---|---|---|
| 1 | ADC1_CH0, touch1 | free |
| 2 | ADC1_CH1, touch2 | **used**: ADKeyboard OUT (`ADKEY_OUT_PIN`) |
| 3 | ADC1_CH2, touch3. ESP32-S3 strapping pin (JTAG source) — general knowledge | **used**: DS18B20 OneWire (`TEMP_SENSOR_PIN`). Works with the 4.7k pull-up in practice; verify against the ESP32-S3 datasheet |
| 10 | ADC1_CH9, SPI_CS, touch10. On the header per the official schematic (see "Relay module") | **used**: relay module CH1 (IN1), UNUSED output, always inactive (`RELAY_COOLER_PIN`), CONFIRMED (decisions 42, 65) |
| 11 | ADC2_CH0, SPI_D, touch11. On the header per the official schematic (see "Relay module") | **used**: relay module CH2 (IN2), the controlled relay: heater OR cooler (`RELAY_HEATER_PIN`), CONFIRMED (decisions 62, 65) |
| 12 | ADC2_CH1, SPI_CLK, touch12 | free on the official pinmap, but a third-party site marks GPIO12 as flash clock: avoid for relays until verified |
| 13 | ADC2_CH2, SPI_Q (general-purpose SPI2/FSPI, not the flash bus), touch13. On the header per the official schematic (see "5V supply for the relay module") | **used**: external START/STOP button to GND, digital input with internal pull-up (`START_STOP_BUTTON_PIN`), CONFIRMED (decision 61) |
| 16 | ADC2_CH5; touch INT on the Touch variant | free on the non-touch board |
| 17 | I2C SCL / U1TXD, ADC2_CH6 | free (reserved for I2C by convention) |
| 18 | I2C SDA / U1RXD, ADC2_CH7 | free (reserved for I2C by convention) |
| 21 | touch RES on the Touch variant | **used**: active buzzer via BC547 low-side switch (`BUZZER_PIN`), CONFIRMED (decision 66). Non-touch board only |
| 43, 44 | UART0 TX/RX, also on the 4-pin JST | free when CDC On Boot is enabled |

Power pins on the headers: 3V, 5V, GND. GPIO levels are **3.3V**, low current.

## Rules for new pins
- Prefer ADC1 pins (1, 2, 3) for analog; ADC2 conflicts with WiFi (not used now, but keep the option).
- Output pins must be LOW/safe at boot and reset. Check strapping behavior first.
- A mechanical relay module is usually 5V-powered with a transistor/optocoupler input and may be active-LOW. Never drive a coil from a GPIO directly. Add a flyback diode if the module does not have one.
- Mains (230V): fuse or breaker + RCD, enclosed box, independent hardware thermal cutoff. This is not a software job.

## Relay module (decisions 42, 62, 65, human-approved)
Facts given by the human (relay markings and product page; not independently verified by an agent):
- LaskaKit 2-channel relay module, 2x Songle **SLA-05VDC-SL-C** (5V coil, SPDT; read by the human on the relays).
- Product page: 5V supply, about **185 mA per relay** (coil), **optocoupler** input, **15-20 mA trigger current per channel**, H/L trigger jumper, contacts AC 240V 30A.
- Trigger jumper set to **H** (High) => active level HIGH: `RELAY_ACTIVE_LEVEL HIGH`, `RELAY_INACTIVE_LEVEL` derived, in `pins.h`. If the jumper moves to L, only those constants change.

Module input labels (as reported by the human, 2026-12-08): **DC+, DC-, COM, CH1, CH2**. Earlier text in this file used the generic names VCC/GND/IN1/IN2; they mean DC+/DC-/CH1/CH2.

Channel mapping (decision 65; ONE controlled relay per decision 62):
| Module input | GPIO | Macro | Use |
|---|---|---|---|
| CH1 (IN1, channel 1) | 10 | `RELAY_COOLER_PIN` | UNUSED; always driven to `RELAY_INACTIVE_LEVEL` (name kept from decision 42; it is NOT a cooling output) |
| CH2 (IN2, channel 2) | 11 | `RELAY_HEATER_PIN` | the controlled relay: drives whichever appliance is plugged into the single socket (heater in HEAT, cooler in COOL, decision 62), contacts **COM/NO** (open when the relay is OFF or unpowered) |

Reason for CH2 (decision 65): the human said only channel 2 will work for her; the cause (CH1 faulty, or the socket wired to CH2) was not stated: **unknown**.

Wiring (low-voltage side, unchanged by decision 65):
- Module DC+ -> 5V (see "5V supply for the relay module").
- Module DC- -> GND.
- Module COM (input side) -> board GND.
- Module CH1 -> GPIO10 (unused, always inactive).
- Module CH2 -> GPIO11 (the controlled relay).
- Input-side **COM** = return of the CH1/CH2 control circuit (optocoupler input); connect it to the board GND (source: the human, 2026-12-08; document not named). Consistent with the H jumper (high-level trigger): a HIGH on CHx drives current from CHx through the opto input to COM. This input-side COM is not the relay contact COM on the load side.
- Safety precheck before the first power-up (module unpowered, continuity meter): COM<->DC+ must **NOT** beep (if it beeps, do not connect COM to GND: it would short 5V); COM<->DC- may beep (same ground).
- The board GND and the module GND are **common** (one shared GND), also when the module has its own 5V supply.
- Load side (COM/NO): nothing connected until the human's explicit approval (decision 43); see "Before connecting mains".

Unknown (not on the product-page facts given): whether the module has a flyback diode across each coil and a driver transistor after the optocoupler (typical for such modules, but not verified), and whether it has a JD-VCC / VCC jumper for a separate coil supply. Check the board visually / the LaskaKit schematic.

GPIO drive note: the input needs 15-20 mA per channel at a 3.3 V GPIO level. This is at the edge of the ESP32-S3 default GPIO drive strength (exact drive current at 3.3 V: not verified from the datasheet in this repo). The module LED can light while the opto current is too low to switch the relay reliably, so the bench test must confirm that the **relay actually clicks** (and, with a meter, that COM-NO closes), not only that the LED lights.

## 5V supply for the relay module
Evidence (gathered by the Lead):
- Official LilyGO schematic `schematic/T_Display_S3.pdf` (https://raw.githubusercontent.com/Xinyuan-LilyGO/T-Display-S3/main/schematic/T_Display_S3.pdf, dated 4/29/2024), "GPIO pin header" block: header nets include GPIO10, GPIO11, GPIO12, GPIO13, +5V, VDD3V3, GND.
- Same schematic, "Power" block: VBUS from USB-C feeds the +5V rail through D3 (1N5819 Schottky, a 1 A part by its generic datasheet), with Q4 SI2307 in the battery path. No fuse, PTC or current limit on VBUS/+5V was found (the "5V/2A" fuse R10 is in the battery connector P3 path). Read from the PDF text layer only; the exact header-pin position relative to D3 is not 100% certain.
- Official README (github.com/Xinyuan-LilyGO/T-Display-S3), electrical table: "VBUS (pin header) | 5V"; text: "The 5V pin header power source comes from USB-C, and the load capacity depends on the USB-C adapter"; "3V pin header load does not exceed 100mA". **No official maximum current for the 5V pin.**

Analysis: with only one channel ever ON (CH2 since decision 65), the module draws about 185 mA (coil) + 15-20 mA (opto), plus the board itself. That fits a 500 mA USB 2.0 port only with little margin; both relays (about 370 mA) plus the board would exceed it. Coil switching noise on a shared 5V rail can also reset (brown-out) the ESP32.

**Recommendation (not a verified rating):**
- Bench tests (no load): the board 5V header may power the module, with a USB adapter of **at least 1 A**, and **only CH2** ever active (decision 65; CH1 always OFF).
- Final build: a **separate regulated 5V supply of at least 1 A** for the relay module, with a **common GND** to the board. If the module has a JD-VCC jumper, feed the coils from the separate supply there. The 3V header pin must not power the module (100 mA limit).
- Human decides before the final build (open question A5).

## Boot state of GPIO10/11
- With the jumper on H the relay switches ON only when the input sources about 15-20 mA through the optocoupler LED. An undriven (high-impedance) pin, or a weak internal pull-up/pull-down (tens of kOhm, well under 1 mA), cannot supply that current, so **the relay stays OFF until firmware drives the pin HIGH**. Firmware must drive both pins to `RELAY_INACTIVE_LEVEL` as early as possible in `setup()`.
- The exact ESP32-S3 reset/boot pull state and any boot-time glitch on GPIO10/11 is **not verified from the datasheet**. GPIO10/11 are not in this file's list of strapping pins (general ESP32-S3 knowledge: strapping pins are 0, 3, 45, 46; verify against the Espressif datasheet).
- Optional, recommended: a **10 kOhm pull-down** from CH1 and from CH2 to GND, so the input is defined LOW even if the GPIO floats.
- **Verification is the bench test** (LED / voltmeter on CH1/CH2 and listening for the relay, no load): both relays stay OFF through power-up, through the reset button, through holding BOOT, and during/after an upload.
- Bench check after decision 65 (no load): while cooking, the **CH2** LED and click must follow the control output (ON/OFF as the thermostat switches, in HEAT and in COOL); **CH1 must stay OFF at all times** (LED never lights, never clicks). If CH1 ever switches, or CH2 does not follow, stop and report: the firmware or the wiring does not match decision 65.

## External START/STOP button (decision 61, human-approved)
- Part (given by the human): 4-leg tactile push button "WJW 14". Each pair of legs is connected internally; the human wires **two diagonal legs**, which are always the switched pair.
- Wiring: GPIO13 <-> button <-> GND. No external resistor.
- Firmware: `pinMode(START_STOP_BUTTON_PIN, INPUT_PULLUP)`; pressed = `START_STOP_BUTTON_ACTIVE_LEVEL` (LOW). Digital input only (GPIO13 is ADC2_CH2; never read as analog, so the ADC2/WiFi conflict does not apply).
- Function: same as ADKeyboard SW5 (decision 61); SW5 keeps working too. The button only requests START/STOP through the input path; it never switches a relay.
- GPIO13 is not a strapping pin (strapping pins 0, 3, 45, 46): **general ESP32-S3 knowledge, verify against the Espressif datasheet**. As an input, holding the button during reset/boot does not change the boot mode.
- GPIO13 has an internal pull-up (weak, typically tens of kOhm; exact value unknown): **general ESP32-S3 knowledge, verify against the Espressif datasheet**.
- Long wires (for example to a button on an enclosure) can pick up noise with only the weak internal pull-up and cause false presses. If that happens on the bench, add an external **10 kOhm pull-up from GPIO13 to 3.3V** and/or a **100 nF capacitor from GPIO13 to GND**. Debouncing is done in firmware (`input.*`).
- Bench test: the input reads not pressed (HIGH) at rest and pressed (LOW) only while the button is held. If it reads pressed all the time or never, the wrong pair of legs is wired.

## Software emergency stop button (decisions 69, 72)
**This is a SOFTWARE stop, NOT a certified emergency stop. An independent hardware cut-off switch on the mains side remains required** (see "Before connecting mains").

Source facts (Lead's text extraction of the official schematic `schematic/T_Display_S3.pdf`, dated 4/29/2024):
- Onboard push button **S3** (SW-PB) between net **KEY** and **GND**.
- **R3 100K** from KEY to **VDD3V3** (external pull-up).
- **C14 100nF** from KEY to GND.
- The KEY -> GPIO14 link was **not readable** in the extracted schematic text. It rests on the official example `examples/factory/pin_config.h` (`#define PIN_BUTTON_2 14`) and `examples/factory/factory.ino` (`OneButton button2(PIN_BUTTON_2, true)`, i.e. active LOW).

Assignment: `ESTOP_BUTTON_PIN` = 14, `ESTOP_BUTTON_ACTIVE_LEVEL` = LOW (in `pins.h`). Firmware: `INPUT_PULLUP` + FALLING-edge interrupt (the internal pull-up is redundant with R3 but harmless).

Status: **ASSUMED** until the human's board check: the pin reads HIGH at rest and LOW only while the button is pressed.

Notes:
- Release (rising) edge time constant: firmware also enables `INPUT_PULLUP`, which is in parallel with R3, so tau = (R3 || R_internal) x C14, which is **less than 10 ms** (10 ms would be R3 alone). The internal pull-up value is not in this repo (typically tens of kOhm: **general ESP32-S3 knowledge, verify against the Espressif datasheet**). ASSUMED example only: with R_internal = 45 kOhm, R3 || R_internal ≈ 31 kOhm and tau ≈ 3 ms. The slow edge still helps against release bounce. The press edge is fast (switch discharges C14 directly). Firmware still debounces (decision 69: 50 ms).
- The slow rising edge on release can create extra FALLING edges if the GPIO input hysteresis is insufficient (hysteresis: unknown, datasheet not in repo). Firmware treats a repeated FALLING edge while the stop is already latched as harmless.
- GPIO14 is not a strapping pin (strapping pins 0, 3, 45, 46): **general ESP32-S3 knowledge, verify against the Espressif datasheet**. Pressing it during reset/boot does not change the boot mode.
- Digital input only: never read as analog or touch (GPIO14 ADC2/touch functions: general ESP32-S3 knowledge; with R3 and C14 on the net such readings would be meaningless anyway).
- Onboard button: needs no external wiring. GPIO14 is not in this file's list of header pins; whether it is also broken out: unknown, and not needed.

## Buzzer (decision 66)
- Part: active buzzer (has its own oscillator): plain digital ON/OFF, no PWM/tone. `BUZZER_ACTIVE_LEVEL` HIGH = buzzing; `BUZZER_INACTIVE_LEVEL` derived, in `pins.h`.
- Final wiring (NPN low-side switch):
  - Buzzer "+" -> 5V.
  - Buzzer other leg -> BC547 **collector**.
  - BC547 **emitter** -> GND.
  - GPIO21 -> about **1 kOhm** (4 x 270 Ohm in series) -> BC547 **base**. A single 270 Ohm is acceptable (about 10 mA from the GPIO).
  - **100 kOhm** from base -> GND (keeps the transistor OFF while GPIO21 floats at boot/reset).
- BC547 pinout: **C-B-E** with the flat side facing you, legs down (general knowledge; check the maker's datasheet for the exact part).
- Substitutes: BC337, BC548, BC549, BC550 (NPN) also work. BC327, BC556, BC557, BC558 are **PNP** and do NOT fit this circuit.
- Boot state: GPIO21 is not a strapping pin (strapping pins 0, 3, 45, 46: general ESP32-S3 knowledge, verify against the Espressif datasheet). With the 100 kOhm base pull-down the buzzer stays silent until firmware drives the pin HIGH; firmware drives it to `BUZZER_INACTIVE_LEVEL` as early as possible in `setup()`. Exact reset/boot pull state of GPIO21: not verified from the datasheet; the bench test confirms it (silent through power-up, reset, BOOT and upload).
- The buzzer current flows from 5V through the transistor, not through the GPIO. Buzzer current: unknown (check the buzzer's datasheet; a typical small active buzzer is well within the BC547 rating).
- Header: GPIO21 must be broken out on the human's board (non-touch variant). **Fallback pin: GPIO16** if 21 is not on her header (same notes: non-strapping, touch INT only on the Touch variant).

## Before connecting mains (prerequisites, decision 43)
Software cannot certify any of this. Until every item is done and the human gives explicit approval, nothing is connected to COM/NO (tests with LED / voltmeter only).
1. Human's explicit approval to connect the appliance / enable a real output.
2. All 230V wiring done by a **licensed person**.
3. An **independent hardware thermal cutoff** (not controlled by the ESP32) in the heater circuit.
4. A **fuse** (or breaker) sized for the appliance.
5. An **RCD**.
6. A **closed enclosure** (no exposed mains on the relay module or terminals).
7. Appliance details known (power, current, own thermostat, heats when plugged in?) and within the relay contact rating (open question A1).
8. Bench test passed: relay OFF through power-up, reset, BOOT and upload; relay clicks when commanded; safety limits in `safety.h` approved by the human (decision 44).
9. Final 5V supply decided (see "5V supply for the relay module").

## Current wiring (from README)
- ADKeyboard OUT -> GPIO2 (ADC, 11 dB). Decoded ranges: SW1 0-300, SW2 301-950, SW3 951-2250 (about 1703 measured 2026-11-22), SW4 2251-3000 (about 2790 measured 2026-11-22; about 2664 earlier), SW5 3001-3400, no button above 3400.
- 2x DS18B20: VDD -> 3.3V, GND -> GND, DQ -> GPIO3 (shared), one 4.7k pull-up between DQ and 3.3V.
- External START/STOP button (decision 61): GPIO13 -> button (two diagonal legs) -> GND, internal pull-up, active LOW.
- Software emergency stop (decisions 69, 72): onboard button S3 KEY on GPIO14 (no external wiring; R3 100K pull-up and C14 100nF onboard), active LOW (ASSUMED until the board check).
- Active buzzer (decision 66): buzzer "+" -> 5V, other leg -> BC547 collector, emitter -> GND; GPIO21 -> about 1 kOhm -> base; 100 kOhm base -> GND. Active HIGH.
