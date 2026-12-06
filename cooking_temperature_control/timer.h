#pragma once
// Cooking state and countdown timer (runtime state only). Owner: control-logic.
// Stage 2 (decisions 13, 50): the timer DURATION and the timer ENABLED flag are settings in
// config_store; this module holds only the runtime state (remaining seconds, cooking active,
// finished flag). The remaining time is never saved to flash.
// Stage 1 (decision 45): E4 timer reaching 0 stops cooking; E3 timer ON while cooking restarts the second.
// The manual timer does not count (and E4 does not fire) while a program runs (program.*, decision 50).
// Stage 3 (decision 53 N4): when the duration setting is changed by any writer other than
// timerAddSeconds() (BLE, reset to defaults) while cooking, the remaining time stays unchanged
// unless it is above the new duration; then remaining = new duration. Detected by polling the
// setting in timerUpdate(), timerGetRemainingSeconds() and timerAddSeconds() (loop task only).
// With the timer ON, a new duration of 0 therefore stops cooking in the next timerUpdate() (E4).
// This module never calls display code.
#include <stdint.h>

// Counts the remaining time down one second every 1000 ms while cooking is active, the timer is
// enabled (config setting) and no program runs. When the timer is enabled and the remaining time
// is 0 while cooking (counted down to 0, or started / edited down to 0), cooking stops and the
// "timer finished" flag is set (E4). Detects the enabled OFF->ON edge from ANY writer (buttons,
// BLE) and then restarts the one-second timestamp if cooking is active (E3).
void timerUpdate();

// True when the timer is switched ON (returns configGetTimerEnabled()).
bool timerIsEnabled();

// Switches the timer ON/OFF through config_store (source LOCAL). The E3 timestamp restart is done
// by timerUpdate() in the same loop() pass.
void timerToggleEnabled();

// While cooking: the remaining seconds. Otherwise: the timer duration setting (the editable
// value). Range 0..CONFIG_TIMER_DURATION_MAX_S (359999), fits an int.
int timerGetRemainingSeconds();

// Button edit (source LOCAL): changes the duration setting by delta (computed signed, stops at 0;
// config_store clamps the upper limit). While cooking, the remaining time changes by the delta
// that was actually applied to the duration, and stops at 0. (Not affected by the N4 rule.)
void timerAddSeconds(int delta);

// True while cooking is active (after START, until STOP, until the timer finishes, or until a
// program ends).
bool timerIsCookingActive();

// Sets the cooking state only; the caller must then update the display itself (display_ui also
// detects the change itself in displayUiRedrawIfNeeded()).
// Inactive -> active (START): remaining = configGetTimerDurationS() and the "timer finished" flag
// is cleared. Called with true while already active: nothing changes (remaining is kept).
void timerSetCookingActive(bool active);

// Restarts the one-second timestamp (previousMillis = millis()) only if the timer is ON.
void timerInitializeForCooking();

// True after the timer stopped cooking by reaching 0; cleared at the next START.
bool timerIsFinished();
