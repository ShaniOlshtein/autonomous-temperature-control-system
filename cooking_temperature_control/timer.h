#pragma once
// Cooking state and countdown timer (runtime state only). Owner: control-logic.
// Stage 0 keeps one remainingSeconds value (decision 13); the duration/remaining split comes in Stage 2.
// Stage 1 (decision 45): E4 timer reaching 0 stops cooking; E3 timer ON while cooking restarts the second.
// This module never calls display code.

// Counts down one second every 1000 ms while cooking is active and the timer is ON.
// When the timer is ON and the remaining time is 0 while cooking (counted down to 0, or started /
// edited down to 0), cooking stops and the "timer finished" flag is set (E4).
void timerUpdate();

// True when the timer is switched ON.
bool timerIsEnabled();

// Switches the timer ON/OFF. If cooking is active, restarts the one-second timestamp so the first
// decrement comes a full second later (E3 fixed).
void timerToggleEnabled();

// Remaining time in seconds.
int timerGetRemainingSeconds();

// Adds delta seconds (may be negative), then clamps < 0 to 0; no upper limit (quirk E5 kept).
void timerAddSeconds(int delta);

// True while cooking is active (after START, until STOP or until the timer finishes).
bool timerIsCookingActive();

// Sets the cooking state only; the caller must then update the display itself.
// Setting it to true (START) clears the "timer finished" flag.
void timerSetCookingActive(bool active);

// Restarts the one-second timestamp (previousMillis = millis()) only if the timer is ON.
void timerInitializeForCooking();

// True after the timer stopped cooking by reaching 0; cleared at the next START.
bool timerIsFinished();
