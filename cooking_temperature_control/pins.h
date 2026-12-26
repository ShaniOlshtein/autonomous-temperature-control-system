#pragma once
// Single source of truth for GPIO assignments. Owner: hardware-pins agent.
// Facts and evidence: docs/hardware.md (official LilyGO T-Display-S3 pin_config.h and pinmap).
// This file defines NO display macros: the TFT_eSPI setup (Setup206_LilyGo_T_Display_S3.h) owns the display pins.

// ---- Reserved pins (documentation only — DO NOT USE for anything else)
// Display: data D0..D7 = 39,40,41,42,45,46,47,48 | RST=5 CS=6 DC=7 WR=8 RD=9
// Board: 15 (power on), 4 (battery voltage), 0 (BOOT button)
// Not usable: 19/20 (native USB), 26..37 (flash / octal PSRAM)

// ---- Pins used by the sketch (CONFIRMED; same names as the existing code)
#define LCD_BL            38   // display backlight (the sketch drives it directly)
#define ADKEY_OUT_PIN      2   // ADKeyboard analog out (ADC1_CH1), read with 11 dB attenuation
#define TEMP_SENSOR_PIN    3   // OneWire data for the DS18B20 sensors (ADC1_CH2; strapping pin, see docs/hardware.md)
#define TEMP_SENSOR_COUNT  2   // number of DS18B20 sensors on the shared bus

// ---- Relay outputs (CONFIRMED by the human, decisions 42, 62, 65; details in docs/hardware.md "Relay module")
// Module: LaskaKit 2-channel, 2x Songle SLA-05VDC-SL-C, optocoupler inputs, H/L trigger jumper set to H.
// Module inputs as labelled: CH1 -> GPIO10, CH2 -> GPIO11 (wiring unchanged by decision 65).
// ONE controlled relay (decision 62/65): CH2 drives whichever appliance (heater OR cooler) is plugged into the socket.
// CH1 is unused and must ALWAYS be driven to RELAY_INACTIVE_LEVEL.
// Both pins are on the header (official LilyGO schematic, "GPIO pin header" block). ADC/strapping notes: docs/hardware.md.
#define RELAY_HEATER_PIN  11   // CONFIRMED: module CH2 = the controlled relay (heater OR cooler, decision 62), contacts COM/NO
#define RELAY_COOLER_PIN  10   // CONFIRMED wired to module CH1, UNUSED: always RELAY_INACTIVE_LEVEL
// Relay active level: the ONLY place that says which level switches a relay ON. Never hardcode HIGH/LOW for a relay.
// Valid only while the module jumper is on H (High trigger). If the jumper moves to L, change only these two lines.
// Bench-check with an LED / voltmeter only (no load, decision 43): relay must stay OFF through power-up, reset and BOOT.
#define RELAY_ACTIVE_LEVEL    HIGH
#define RELAY_INACTIVE_LEVEL  ((RELAY_ACTIVE_LEVEL == HIGH) ? LOW : HIGH)

// ---- External START/STOP button (CONFIRMED by the human, decision 61; details in docs/hardware.md)
// 4-leg tactile button, two diagonal legs: GPIO13 <-> GND. No external resistor: use pinMode(START_STOP_BUTTON_PIN, INPUT_PULLUP).
// Digital input only (GPIO13 is ADC2_CH2; it is never read as analog). Same function as ADKeyboard SW5; SW5 keeps working.
#define START_STOP_BUTTON_PIN           13   // external START/STOP button to GND, INPUT_PULLUP, active LOW (decision 61)
#define START_STOP_BUTTON_ACTIVE_LEVEL  LOW  // pressed = LOW; never hardcode the level elsewhere

// ---- Software emergency stop button (decision 69, 72). SOFTWARE stop, NOT a certified E-stop.
// Onboard button S3 "KEY": schematic T_Display_S3.pdf (4/29/2024): R3 100K pull-up to 3V3,
// switch to GND, C14 100nF to GND; LilyGO pin_config.h PIN_BUTTON_2 = 14. Active level ASSUMED
// until the human's board check (HIGH at rest, LOW pressed). Firmware: INPUT_PULLUP + FALLING interrupt.
#define ESTOP_BUTTON_PIN           14
#define ESTOP_BUTTON_ACTIVE_LEVEL  LOW   // pressed = LOW, interrupt on FALLING

// ---- Buzzer (CONFIRMED by the human, decision 66; wiring in docs/hardware.md "Buzzer (decision 66)")
// Active buzzer: plain digital ON/OFF (no PWM/tone). Drive it to BUZZER_INACTIVE_LEVEL as early as possible in setup().
// Never hardcode HIGH/LOW for the buzzer; use these constants.
#define BUZZER_PIN             21   // active buzzer via NPN low-side (BC547), + to 5V (decision 66)
#define BUZZER_ACTIVE_LEVEL    HIGH // HIGH = buzzing
#define BUZZER_INACTIVE_LEVEL  ((BUZZER_ACTIVE_LEVEL == HIGH) ? LOW : HIGH)
