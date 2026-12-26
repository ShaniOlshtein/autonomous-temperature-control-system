#pragma once
// Safety layer and the ONLY relay driver. Owner: control-logic.
// Contract file (AGENTS.md): constants change only through the Lead with the human's approval.
//
// Responsibilities:
//  - Drives both relay pins inactive as the very first action in setup() (safetyInit()).
//  - Decides the real output of the ONE controlled relay (RELAY_HEATER_PIN, CH2) from the thermostat's
//    request, the mode, the sensor state, the hard limits, the lockouts, the wrong-direction check
//    and the minimum ON/OFF times (safetyUpdate()). The relay drives whichever appliance (heater or
//    cooler) the human plugged into the single socket; the HOT/COLD mode setting says which one
//    (decisions 62, 64).
//  - The unused relay (RELAY_COOLER_PIN, CH1) is never driven active anywhere. Only
//    RELAY_INACTIVE_LEVEL is ever written to it (decisions 62, 65).
//  - Interlock: the relay is ON only for a demand that matches the current mode; a mode change
//    while the relay is ON switches it OFF immediately.
//  - Arms the task watchdog for the loop task (safetyEnableWatchdog(), last call in setup()).
#include <stdint.h>

// ---- Hard limits (compile-time constants; never changeable over BLE, buttons or settings)

// Hard maximum temperature in degrees C, compared with the HOTTEST valid sensor, in BOTH modes.
// At or above it the relay is OFF immediately and an over-temperature lockout latches.
// Human-approved value (decisions 63, 64).
constexpr float SAFETY_HARD_MAX_C = 105.0f;

// The over-temperature lockout clears only when cooking is not active AND the hottest valid sensor
// is below SAFETY_HARD_MAX_C - SAFETY_OVERTEMP_RELEASE_C.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr float SAFETY_OVERTEMP_RELEASE_C = 5.0f;

// Hard minimum temperature in degrees C, compared with the COLDEST valid sensor, in BOTH modes
// (decision 64: protects against a cooler plugged in while the mode is HEAT). At or below it the
// relay is OFF immediately and an under-temperature lockout latches.
// Human-approved value (decisions 62, 64).
constexpr float SAFETY_HARD_MIN_C = -10.0f;

// The under-temperature lockout clears only when cooking is not active AND the coldest valid sensor
// is above SAFETY_HARD_MIN_C + SAFETY_UNDERTEMP_RELEASE_C (= -5.0 C).
// ASSUMED (decision 64, mirrors SAFETY_OVERTEMP_RELEASE_C)
constexpr float SAFETY_UNDERTEMP_RELEASE_C = 5.0f;

// Minimum time the relay stays ON before a normal (hysteresis) OFF, in ms, both modes (decision 64).
// A safety or user OFF (fault, hard limit, lockout, wrong direction, STOP, mode change, timer
// finished) is always immediate.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_MIN_ON_MS = 30000UL;

// Minimum time the relay stays OFF before it may switch ON again in HEAT mode, in ms.
// Counts from the last relay switch (either mode), and from boot for the first ON.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_MIN_OFF_MS = 30000UL;

// Minimum time the relay stays OFF before it may switch ON again in COOL mode, in ms (compressor
// protection). Counts from the last relay switch (either mode), and from boot for the first ON.
// Human-approved value (decisions 62, 64).
constexpr unsigned long SAFETY_MIN_OFF_COOL_MS = 300000UL;

// Wrong-direction protection (decision 63): when the relay has been ON continuously for at least
// SAFETY_WRONG_DIR_MS and the sensor average moved at least SAFETY_WRONG_DIR_C the wrong way since
// it switched ON (rising in COOL, falling in HEAT), the relay goes OFF and a fault latches until
// cooking is stopped.
// ASSUMED (decision 63) — values to be tuned on the bench
constexpr unsigned long SAFETY_WRONG_DIR_MS = 600000UL;
constexpr float SAFETY_WRONG_DIR_C = 1.0f;

// Two valid sensors that differ by more than this (degrees C) = "sensors differ" WARNING only
// (status bit 2, shown on BLE). Never a fault: no relay OFF, no lockout, no buzzer; control uses the
// average of the sensors (decision 67). Human-approved value (decision 67).
constexpr float SAFETY_SENSOR_WARN_DIFF_C = 20.0f;

// No reading with all sensors valid for this long (ms) = "sensor stale" fault.
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned long SAFETY_SENSOR_STALE_MS = 10000UL;

// Task watchdog timeout for the loop task, in seconds. This is NOT set by the sketch: it is the
// value the ESP32 core 3.3.11 ships in its sdkconfig (CONFIG_ESP_TASK_WDT_TIMEOUT_S = 5, with
// CONFIG_ESP_TASK_WDT_PANIC = 1 and panic => reboot). safety.cpp has a static_assert that fails the
// compile if the core's value differs from this constant. (Value from the core, not from decision 44.)
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr unsigned SAFETY_WATCHDOG_TIMEOUT_S = 5;

// Dry-run mode: true = the relay pin is NEVER driven active; the decisions are only logged on
// Serial ("RELAY ON ... (dry-run)"). false = the relay pin follows the decision (bench test with an
// LED / voltmeter, no load, decision 43).
// ASSUMPTION (control-logic, not in decision 44): false, because the Stage 1 bench test must hear
// the relay click (docs/hardware.md "GPIO drive note").
// ASSUMED (decision 44) — human approval required before a heater is connected
constexpr bool SAFETY_DRY_RUN = false;

// ---- Status bits (docs/ble_spec.md "Status bits", see safetyGetStatusBits())
constexpr uint16_t SAFETY_STATUS_SENSOR1_FAULT   = 1u << 0;
constexpr uint16_t SAFETY_STATUS_SENSOR2_FAULT   = 1u << 1;
constexpr uint16_t SAFETY_STATUS_SENSORS_DISAGREE = 1u << 2;  // sensors differ by more than SAFETY_SENSOR_WARN_DIFF_C (warning only, not a fault)
constexpr uint16_t SAFETY_STATUS_OVERTEMP_LOCKOUT = 1u << 3;
constexpr uint16_t SAFETY_STATUS_HEATER_ON       = 1u << 4;  // relay ON, switched ON in HEAT mode
constexpr uint16_t SAFETY_STATUS_COOLER_ON       = 1u << 5;  // relay ON, switched ON in COOL mode (same relay)
constexpr uint16_t SAFETY_STATUS_RUNNING         = 1u << 6;  // cooking active
constexpr uint16_t SAFETY_STATUS_TIMER_FINISHED  = 1u << 7;
constexpr uint16_t SAFETY_STATUS_SENSOR_STALE    = 1u << 8;  // no fully valid reading for SAFETY_SENSOR_STALE_MS
constexpr uint16_t SAFETY_STATUS_PROGRAM_RUNNING = 1u << 9;  // (Stage 2): programIsRunning()
constexpr uint16_t SAFETY_STATUS_PROGRAM_FINISHED = 1u << 10; // (Stage 2): programIsFinished()
constexpr uint16_t SAFETY_STATUS_WRONG_DIRECTION = 1u << 11; // wrong-direction fault latched until STOP
constexpr uint16_t SAFETY_STATUS_UNDERTEMP_LOCKOUT = 1u << 12; // hard-minimum lockout latched
// Bits 13-15: reserved, 0.

// FIRST call in setup(): drives BOTH relay pins to RELAY_INACTIVE_LEVEL, configures them as
// outputs and drives them inactive again. Starts the minimum-OFF time from boot. Prints nothing.
void safetyInit();

// LAST call in setup(): subscribes the Arduino loop task to the task watchdog (core 3.3.11
// enableLoopWDT()). The core's loop task feeds it before every loop() pass; a loop() pass that
// hangs longer than SAFETY_WATCHDOG_TIMEOUT_S panics and reboots the chip (relays OFF at boot).
// If arming fails, the relay stays OFF until reboot and a line is printed.
void safetyEnableWatchdog();

// Called every loop() pass AFTER thermostatUpdate(): updates the lockouts and the wrong-direction
// fault, applies the relay decision to the controlled relay (RELAY_HEATER_PIN, CH2), re-asserts the
// unused relay (RELAY_COOLER_PIN, CH1) inactive,
// and prints one Serial line on every relay change and every status change.
void safetyUpdate();

// True when the controlled relay (RELAY_HEATER_PIN, CH2) is ON in either mode (in dry-run: when it would be ON).
bool safetyIsRelayOn();

// True when the relay is ON and was switched ON in HEAT mode.
bool safetyIsHeaterOn();

// True when the relay is ON and was switched ON in COOL mode.
bool safetyIsCoolerOn();

// True while the over-temperature lockout is latched.
bool safetyIsOverTempLockout();

// True while the under-temperature (hard minimum) lockout is latched.
bool safetyIsUnderTempLockout();

// True while the wrong-direction fault is latched (cleared when cooking is not active).
bool safetyIsWrongDirectionFault();

// Status bitmask (SAFETY_STATUS_* above, docs/ble_spec.md section 12).
uint16_t safetyGetStatusBits();

// ---- Software emergency stop (decisions 69, 72)
// This is a SOFTWARE stop, NOT a certified emergency stop. An independent hardware cut-off switch
// on the mains side remains required.
// Button: ESTOP_BUTTON_PIN (pins.h). The ISR in input.* only records the press; the relay is
// switched here, in the loop task. The latch lives in RAM only: a reset clears it (relays are OFF
// and cooking is inactive after boot anyway). The latch is a fault for safetyUpdate() (relay stays
// OFF). It has no status bit and is not in the buzzer fault mask (decision 69, ASSUMED by the Lead).

// FIRST call in loop(). Takes a pending request from inputTakeEstopRequest() (input.h). On a
// request: drives the controlled relay pin (RELAY_HEATER_PIN) to RELAY_INACTIVE_LEVEL at once (no
// minimum-ON wait) and re-asserts RELAY_COOLER_PIN inactive, takes micros() right after the write,
// records the relay as OFF (the minimum-OFF time restarts only if the relay was ON), calls
// cookingStop(), latches the stop and prints "ESTOP response: <N> us" (ISR stamp to relay OFF,
// wrap-safe; includes the wait for this loop() pass). A request while already latched is handled
// and printed again, marked "(repeat, already latched)". safetyUpdate() also takes a pending
// request (same routine, same print) right before its relay decision, so a press later in the
// pass cannot let the relay switch ON in that pass.
void safetyEstopUpdate();

// True while the software emergency stop is latched. While latched every START is refused
// (cooking.* returns COOKING_BUSY) and the relay stays OFF.
bool safetyIsEstopLatched();

// Releases the latch (input.* calls it after SW1 is held 3 s while latched, decision 69): the
// state is IDLE with the relay OFF; nothing starts (a normal START is needed). Prints one line.
// No-op when not latched.
void safetyEstopRelease();
