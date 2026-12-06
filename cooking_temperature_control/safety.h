#pragma once
// Safety layer and the ONLY relay driver. Owner: control-logic.
// Contract file (AGENTS.md): constants change only through the Lead with the human's approval.
//
// Responsibilities:
//  - Drives both relay pins inactive as the very first action in setup() (safetyInit()).
//  - Decides the real heater output from the thermostat's request, the sensor state, the hard
//    limit, the over-temperature lockout and the minimum ON/OFF times (safetyUpdate()).
//  - The cooler output (RELAY_COOLER_PIN) is never driven active anywhere: no cooler exists
//    (decision 42). Only RELAY_INACTIVE_LEVEL is ever written to it.
//  - Arms the task watchdog for the loop task (safetyEnableWatchdog(), last call in setup()).
#include <stdint.h>

// ---- Hard limits (compile-time constants; never changeable over BLE, buttons or settings)

// Hard maximum temperature in degrees C, compared with the HOTTEST valid sensor.
// At or above it the heater is OFF immediately and an over-temperature lockout latches.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr float SAFETY_HARD_MAX_C = 105.0f;

// The lockout clears only when cooking is not active AND the hottest valid sensor is below
// SAFETY_HARD_MAX_C - SAFETY_OVERTEMP_RELEASE_C.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr float SAFETY_OVERTEMP_RELEASE_C = 5.0f;

// No hard minimum temperature: there is no cooler (decision 42/44). If a cooling output is ever
// approved, a SAFETY_HARD_MIN_C constant must be added here first (human decision).

// Minimum time the heater relay stays ON before a normal (hysteresis) OFF, in ms.
// A safety or user OFF (fault, over-temperature, STOP, COLD, timer finished) is always immediate.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_MIN_ON_MS = 30000UL;

// Minimum time the heater relay stays OFF before it may switch ON again, in ms.
// Counts from boot for the first ON.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_MIN_OFF_MS = 30000UL;

// Two valid sensors that differ by more than this (degrees C) = "sensors disagree" fault.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr float SAFETY_SENSOR_MAX_DIFF_C = 5.0f;

// No fully valid sensor reading for this long (ms) = "sensor stale" fault.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_SENSOR_STALE_MS = 10000UL;

// Task watchdog timeout for the loop task, in seconds. This is NOT set by the sketch: it is the
// value the ESP32 core 3.3.11 ships in its sdkconfig (CONFIG_ESP_TASK_WDT_TIMEOUT_S = 5, with
// CONFIG_ESP_TASK_WDT_PANIC = 1 and panic => reboot). safety.cpp has a static_assert that fails the
// compile if the core's value differs from this constant. (Value from the core, not from decision 44.)
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned SAFETY_WATCHDOG_TIMEOUT_S = 5;

// Dry-run mode: true = the heater pin is NEVER driven active; the decisions are only logged on
// Serial ("HEATER ON (dry-run)"). false = the heater pin follows the decision (bench test with an
// LED / voltmeter, no load, decision 43).
// ASSUMPTION (control-logic, not in decision 44): false, because the Stage 1 bench test must hear
// the relay click (docs/hardware.md "GPIO drive note").
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr bool SAFETY_DRY_RUN = false;

// ---- Status bits (docs/ble_spec.md "Status bits"; bits 8-10 are new, see safetyGetStatusBits())
constexpr uint16_t SAFETY_STATUS_SENSOR1_FAULT   = 1u << 0;
constexpr uint16_t SAFETY_STATUS_SENSOR2_FAULT   = 1u << 1;
constexpr uint16_t SAFETY_STATUS_SENSORS_DISAGREE = 1u << 2;
constexpr uint16_t SAFETY_STATUS_OVERTEMP_LOCKOUT = 1u << 3;
constexpr uint16_t SAFETY_STATUS_HEATER_ON       = 1u << 4;
constexpr uint16_t SAFETY_STATUS_COOLER_ON       = 1u << 5;  // always 0 (no cooler)
constexpr uint16_t SAFETY_STATUS_RUNNING         = 1u << 6;  // cooking active
constexpr uint16_t SAFETY_STATUS_TIMER_FINISHED  = 1u << 7;
constexpr uint16_t SAFETY_STATUS_SENSOR_STALE    = 1u << 8;  // new: no fully valid reading for SAFETY_SENSOR_STALE_MS
constexpr uint16_t SAFETY_STATUS_PROGRAM_RUNNING = 1u << 9;  // new (Stage 2): programIsRunning()
constexpr uint16_t SAFETY_STATUS_PROGRAM_FINISHED = 1u << 10; // new (Stage 2): programIsFinished()

// FIRST call in setup(): drives BOTH relay pins to RELAY_INACTIVE_LEVEL, configures them as
// outputs and drives them inactive again. Starts the minimum-OFF time from boot. Prints nothing.
void safetyInit();

// LAST call in setup(): subscribes the Arduino loop task to the task watchdog (core 3.3.11
// enableLoopWDT()). The core's loop task feeds it before every loop() pass; a loop() pass that
// hangs longer than SAFETY_WATCHDOG_TIMEOUT_S panics and reboots the chip (relays OFF at boot).
// If arming fails, the heater stays OFF until reboot and a line is printed.
void safetyEnableWatchdog();

// Called every loop() pass AFTER thermostatUpdate(): applies the heater decision to the relay
// pin, re-asserts the cooler pin inactive, updates the lockout, and prints one Serial line on
// every relay change and every status change.
void safetyUpdate();

// True when the heater output is ON (in dry-run: when it would be ON).
bool safetyIsHeaterOn();

// True while the over-temperature lockout is latched.
bool safetyIsOverTempLockout();

// Status bitmask (SAFETY_STATUS_* above). Bits 0-7 match docs/ble_spec.md; bit 8 = sensor stale;
// bit 9 = program running; bit 10 = program finished.
uint16_t safetyGetStatusBits();
