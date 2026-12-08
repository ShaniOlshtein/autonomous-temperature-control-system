#pragma once
// Program runner (decisions 47, 50). Owner: control-logic.
// Runs the program stored in config_store (configGetProgram()): up to CONFIG_PROGRAM_MAX_STEPS
// steps {target 0.1 C, hold s}. Never touches a relay: while a program runs, thermostat.* uses
// programGetTargetC() as the target and safety.* still decides the output.
//
// Rules (decision 50):
//  - The program is copied when it starts. If the stored program is changed or cleared while it
//    runs, the program stops AND cooking stops (safe state). Detected by comparing with the copy
//    every pass (the config change callback is not used: BLE owns the single slot).
//  - A step's hold starts the first time the sensor average reaches the step target band
//    (decision 64): HEAT avg >= step target - heat hysteresis (configGetHeatHysteresisC()),
//    COOL avg <= step target + cool hysteresis (configGetCoolHysteresisC()); the mode is read
//    every pass (configGetIsHot()). Once started, the hold keeps counting during a sensor fault
//    (the relay is OFF by safety anyway).
//  - After the last step's hold: cooking stops and the "program finished" flag is set.
//  - If cooking is stopped by anything else (STOP button, BLE, ...), the program stops (no
//    finished flag).
//  - While a program runs the manual timer does not count (timer.*).
// Loop task only.
#include <stdint.h>

// Starts the stored program at step 0 and starts cooking (timerSetCookingActive(true)).
// If cooking was already active (manual), the program takes over. A running program restarts at
// step 0. Returns false (nothing changes) if no program is stored.
bool programStart();

// Stops a running program AND stops cooking. Does nothing if no program runs.
void programStop();

// Call every loop() pass after timerUpdate() and before thermostatUpdate().
void programUpdate();

// True while a program runs.
bool programIsRunning();

// 0-based index of the current step (while running), or of the last step (after it finished).
uint8_t programGetStepIndex();

// Step count of the running / finished program; otherwise the count of the stored program (0 = none).
uint8_t programGetStepCount();

// True while the current step's hold time is counting.
bool programIsHolding();

// Seconds left in the current step's hold (rounded up): the full hold before the hold starts,
// 0 when no program runs.
uint32_t programGetStepRemainingS();

// True after a program ran to its end; cleared at the next programStart() or manual START.
bool programIsFinished();

// Current step target in C while a program runs; NAN otherwise.
float programGetTargetC();
