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
// With the countdown armed, a new duration of 0 therefore stops cooking in the next timerUpdate() (E4).
// Decision 66 ("no timer" run): START with the timer ON and 00:00, or switching the timer ON at
// 00:00 while cooking, does NOT arm the countdown: cooking runs on the thermostat/safety rules until
// STOP. Time added by a button edit during such a run arms the countdown from that moment (a BLE
// duration write never raises the remaining time, N4, so it does not arm it). Once armed, reaching
// 0 (counted down or edited down) stops cooking as before.
// This module never calls display code.
#include <stdint.h>

// Counts the remaining time down one second every 1000 ms while cooking is active, the timer is
// enabled (config setting), the countdown is armed and no program runs. When armed and the
// remaining time is 0 (counted down to 0, or edited down to 0), cooking stops and the "timer
// finished" flag is set (E4). Detects the enabled OFF->ON edge from ANY writer (buttons, BLE),
// restarts the one-second timestamp if cooking is active (E3) and arms the countdown only if time
// is left (decision 66).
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
// is cleared; the countdown is armed only if the timer is ON and remaining > 0 (decision 66).
// Called with true while already active: nothing changes (remaining is kept). false disarms.
void timerSetCookingActive(bool active);

// Restarts the one-second timestamp (previousMillis = millis()) only if the timer is ON.
void timerInitializeForCooking();

// True after the timer stopped cooking by reaching 0; cleared at the next START.
bool timerIsFinished();

// Decision 66: true while cooking with an armed countdown (counting, or paused because the timer
// was switched OFF). False in a "no timer" run (display shows "--:--") and while stopped.
bool timerIsCountdownArmed();
