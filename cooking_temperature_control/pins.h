#pragma once
// Single source of truth for GPIO assignments. Owner: hardware-pins agent.
// Facts and evidence: docs/hardware.md (official LilyGO T-Display-S3 pin_config.h and pinmap).
// This file defines NO display macros: the TFT_eSPI setup (Setup206_LilyGo_T_Display_S3.h) owns the display pins.

// ---- Reserved pins (documentation only — DO NOT USE for anything else)
// Display: data D0..D7 = 39,40,41,42,45,46,47,48 | RST=5 CS=6 DC=7 WR=8 RD=9
// Board: 15 (power on), 4 (battery voltage), 0 (BOOT button), 14 (second onboard button)
// Not usable: 19/20 (native USB), 26..37 (flash / octal PSRAM)

// ---- Pins used by the sketch (CONFIRMED; same names as the existing code)
#define LCD_BL            38   // display backlight (the sketch drives it directly)
#define ADKEY_OUT_PIN      2   // ADKeyboard analog out (ADC1_CH1), read with 11 dB attenuation
#define TEMP_SENSOR_PIN    3   // OneWire data for the DS18B20 sensors (ADC1_CH2; strapping pin, see docs/hardware.md)
#define TEMP_SENSOR_COUNT  2   // number of DS18B20 sensors on the shared bus

// ---- Relay outputs (CONFIRMED by the human, decision 42; details in docs/hardware.md "Relay module")
// Module: LaskaKit 2-channel, 2x Songle SLA-05VDC-SL-C, optocoupler inputs, H/L trigger jumper set to H.
// Both pins are on the header (official LilyGO schematic, "GPIO pin header" block). ADC/strapping notes: docs/hardware.md.
#define RELAY_HEATER_PIN  10   // CONFIRMED: module IN1 = channel 1 = heater, contacts COM/NO
#define RELAY_COOLER_PIN  11   // CONFIRMED wired to module IN2 = channel 2, UNUSED: must ALWAYS be driven to
                               // RELAY_INACTIVE_LEVEL unless the human approves a cooling output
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
