#pragma once
// Active buzzer alerts (decision 66). Owner: control-logic (ASSUMED by the Lead, decision 66).
// Pin and levels only from pins.h (BUZZER_PIN, BUZZER_ACTIVE_LEVEL, BUZZER_INACTIVE_LEVEL).
// The buzzer NEVER affects relay control or timing: it only reads getters (safety, timer,
// thermostat, program), writes only BUZZER_PIN, uses millis() and never delay().
//
// LONG alarm (500 ms ON / 500 ms OFF, until buzzerSilence() or 2 min), started on:
//  - a NEW safety fault: any armed one of these status bits (safetyGetStatusBits()) is set:
//    sensor 1 fault, sensor 2 fault, sensor stale, over-temperature lockout,
//    under-temperature lockout, wrong direction. The "sensors differ" bit 2 is a warning only and
//    never sounds (decision 67). Fault alarms start ONLY while cooking is active
//    (timerIsCookingActive() || programIsRunning(), decision 68); a fault present while not
//    cooking stays armed and alarms right after the next START. Fault bits are evaluated only
//    after a boot grace (BUZZER_BOOT_GRACE_MS), because the sensor fault bits are set at every
//    boot until the first read. An alarm already sounding when cooking stops keeps sounding until
//    buzzerSilence() or 2 min.
//    A fault bit that already alarmed alarms again only after it was clear continuously for
//    BUZZER_FAULT_REARM_MS (a flapping sensor does not keep restarting the alarm).
//  - the timer finishing (0->1 edge of timerIsFinished()),
//  - a program finishing (0->1 edge of programIsFinished()).
// A new trigger during an alarm restarts the 2 min window.
//
// SHORT beep (2 x 150 ms, 150 ms gap): the first 0->1 edge of thermostatIsTargetReached() after
// each START (manual or program). Skipped (but counted as done) while the long alarm sounds.
#include <stdint.h>

// Call in setup() right after safetyInit(): presets BUZZER_INACTIVE_LEVEL, sets the pin as an
// output and drives it inactive. Prints nothing (Serial is not started yet).
void buzzerInit();

// Call every loop() pass after safetyUpdate(): detects the triggers and drives the pattern.
void buzzerUpdate();

// Called by input.* on any button press (display-ui): stops the long alarm and a short beep.
// Returns true if something was sounding (input.* then consumes that press).
bool buzzerSilence();

// True while the long alarm sounds (for an optional on-screen hint).
bool buzzerIsAlarmActive();
