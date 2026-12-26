#pragma once
// UART (USB CDC Serial) command interface, contract docs/uart_spec.md (decision 74).
// Owner: control-logic.
//
// Rules:
//  - Loop task only (setup()/loop()); not thread safe.
//  - Non-blocking: reads at most SERIAL_CMD_MAX_BYTES_PER_PASS bytes per call, never waits for
//    input and never calls delay(). Output uses Serial, which never blocks (Serial.setTxTimeoutMs(0)
//    in setup(), decision 37).
//  - Never touches a relay pin. START/STOP go through cooking.* (cookingStartManual(),
//    cookingStop()); settings go through config_store setters with CONFIG_SRC_INTERNAL, so range
//    validation stays in config_store (out of range => rejected, never clamped). Status values are
//    read through the modules' getters only.
//  - No heap use (no String): one fixed line buffer.
#include <stdint.h>

// Line buffer size in bytes, including the terminating NUL (at most 63 characters per line).
constexpr uint8_t SERIAL_CMD_LINE_MAX = 64;

// Maximum number of bytes read from Serial in one serialCmdUpdate() call (flood protection).
constexpr uint8_t SERIAL_CMD_MAX_BYTES_PER_PASS = 64;

// Period of the automatic STATUS report while REPORT is ON, in ms.
constexpr unsigned long SERIAL_CMD_REPORT_PERIOD_MS = 2000UL;

// Call once in setup() after Serial.begin() and configInit(). Clears the line buffer, sets
// REPORT ON (RAM only) and starts the report period. Prints nothing.
void serialCmdInit();

// Call every loop() pass (after bleServiceUpdate(), before timerUpdate()). Reads pending input,
// executes complete lines (one reply line each, see docs/uart_spec.md section 4) and prints the
// periodic STATUS line every SERIAL_CMD_REPORT_PERIOD_MS while REPORT is ON.
void serialCmdUpdate();
