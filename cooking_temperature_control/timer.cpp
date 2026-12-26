// Cooking state and countdown timer (runtime state only). Owner: control-logic.
// Stage 2 (decisions 13, 50): duration and enabled are config_store settings; remaining is runtime.
// Stage 1 (decision 45): E4 (timer at 0 stops cooking, sets "finished") and E3 (timer ON while
// cooking restarts the one-second timestamp).
// Stage 3 (decision 53 N4): a non-button duration change clamps the remaining time (see below).
// Decision 66: START (or timer ON) with 00:00 = "no timer" run; E4 fires only while armed.
// This module never calls display code.
#include <Arduino.h>
#include "timer.h"
#include "config_store.h"
#include "program.h"

static unsigned long previousMillis = 0;
static uint32_t remainingSeconds = 0;   // valid while cookingActive; set from the duration at START
static bool cookingActive = false;
static bool timerFinished = false;
static bool lastEnabled = false;        // for the E3 OFF->ON edge (any writer)
// Decision 66: true while cooking with a countdown that counts (or is paused by disabling the
// timer). False in a "no timer" run (START or timer ON with 00:00) and while stopped. E4 fires
// only while armed.
static bool countdownArmed = false;
static uint32_t lastSeenDurationS = 0;  // duration setting last seen by this module (N4)

// Decision 53 N4: a duration change made by any writer other than timerAddSeconds() (BLE,
// reset to defaults, ...) leaves the remaining time unchanged, unless the remaining time is
// above the new duration; then remaining = new duration. Polled (the config change callback is
// owned by BLE). Called at the start of every timer entry point that reads or changes the
// remaining time, so the result does not depend on the loop() order.
static void applyExternalDurationChange()
{
  uint32_t d = configGetTimerDurationS();
  if (d == lastSeenDurationS)
  {
    return;
  }
  lastSeenDurationS = d;
  if (cookingActive && remainingSeconds > d)
  {
    remainingSeconds = d;
    Serial.printf("Timer: duration changed to %lu s, remaining reduced to it\n", (unsigned long)d);
  }
}

void timerUpdate()
{
  applyExternalDurationChange();

  bool enabled = configGetTimerEnabled();
  bool enabledEdge = enabled && !lastEnabled;
  lastEnabled = enabled;

  // E3: the timer became enabled while cooking (button or any other writer): the current second
  // starts now.
  // Decision 66: switched ON with 00:00 = no timer (not armed); with time left = armed.
  if (enabledEdge && cookingActive)
  {
    previousMillis = millis();
    countdownArmed = (remainingSeconds > 0);
  }

  // The manual timer does not run while a program runs (decision 50).
  if (!cookingActive || !enabled || programIsRunning())
  {
    return;
  }

  // Decision 66: time added (button edit) during a "no timer" run starts the countdown now.
  if (!countdownArmed && remainingSeconds > 0)
  {
    countdownArmed = true;
    previousMillis = millis();
    Serial.printf("Timer: countdown started (%lu s)\n", (unsigned long)remainingSeconds);
  }

  if (!countdownArmed)
  {
    return; // "no timer" run: cooking continues until STOP
  }

  if (remainingSeconds > 0)
  {
    unsigned long currentMillis = millis();

    if (currentMillis - previousMillis >= 1000)
    {
      previousMillis = currentMillis;
      remainingSeconds--;
    }
  }

  // E4: the countdown is armed and no time is left => cooking stops. Decision 66: this applies
  // when it counts down to 0 and when the remaining time is edited down to 0 (buttons, or the N4
  // clamp after a BLE duration of 0) while armed; NOT to START at 00:00 (that run is never armed).
  if (remainingSeconds == 0)
  {
    cookingActive = false;
    countdownArmed = false;
    timerFinished = true;
    Serial.println("Timer finished: cooking stopped");
  }
}

bool timerIsEnabled()
{
  return configGetTimerEnabled();
}

void timerToggleEnabled()
{
  configSetTimerEnabled(!configGetTimerEnabled(), CONFIG_SRC_LOCAL);
}

int timerGetRemainingSeconds()
{
  applyExternalDurationChange();
  uint32_t s = cookingActive ? remainingSeconds : configGetTimerDurationS();
  return (int)s; // <= CONFIG_TIMER_DURATION_MAX_S (359999)
}

void timerAddSeconds(int delta)
{
  applyExternalDurationChange(); // first settle any pending non-button change (N4 rule)

  int32_t oldDuration = (int32_t)configGetTimerDurationS();
  int32_t wanted = oldDuration + (int32_t)delta;
  if (wanted < 0)
  {
    wanted = 0; // config_store NOTE: never pass a wrapped negative value
  }
  configSetTimerDurationS((uint32_t)wanted, CONFIG_SRC_LOCAL);
  int32_t applied = (int32_t)configGetTimerDurationS() - oldDuration;

  if (cookingActive)
  {
    int32_t r = (int32_t)remainingSeconds + applied;
    remainingSeconds = (r < 0) ? 0 : (uint32_t)r;
  }
  lastSeenDurationS = configGetTimerDurationS(); // button edit: already applied by the delta rule
}

bool timerIsCookingActive()
{
  return cookingActive;
}

void timerSetCookingActive(bool active)
{
  if (active && !cookingActive)
  {
    remainingSeconds = configGetTimerDurationS(); // START: remaining = duration (decision 50)
    lastSeenDurationS = remainingSeconds;
    timerFinished = false;
    // Decision 66: START with the timer ON at 00:00 = no timer.
    countdownArmed = configGetTimerEnabled() && remainingSeconds > 0;
  }
  if (!active)
  {
    countdownArmed = false;
  }
  cookingActive = active;
}

bool timerIsCountdownArmed()
{
  return countdownArmed;
}

void timerInitializeForCooking()
{
  if (configGetTimerEnabled())
  {
    previousMillis = millis();
  }
}

bool timerIsFinished()
{
  return timerFinished;
}
