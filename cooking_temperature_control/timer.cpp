// Cooking state and countdown timer (runtime state only). Owner: control-logic.
// Stage 2 (decisions 13, 50): duration and enabled are config_store settings; remaining is runtime.
// Stage 1 (decision 45): E4 (timer at 0 stops cooking, sets "finished") and E3 (timer ON while
// cooking restarts the one-second timestamp).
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

void timerUpdate()
{
  bool enabled = configGetTimerEnabled();
  bool enabledEdge = enabled && !lastEnabled;
  lastEnabled = enabled;

  // E3: the timer became enabled while cooking (button or any other writer): the current second
  // starts now.
  if (enabledEdge && cookingActive)
  {
    previousMillis = millis();
  }

  // The manual timer does not run while a program runs (decision 50).
  if (!cookingActive || !enabled || programIsRunning())
  {
    return;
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

  // E4: the timer is ON and no time is left => cooking stops.
  // ASSUMPTION (Stage 1, kept): this also applies when START is pressed with the timer ON at 00:00,
  // or the time is edited down to 0 while cooking.
  if (remainingSeconds == 0)
  {
    cookingActive = false;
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
  uint32_t s = cookingActive ? remainingSeconds : configGetTimerDurationS();
  return (int)s; // <= CONFIG_TIMER_DURATION_MAX_S (359999)
}

void timerAddSeconds(int delta)
{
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
    timerFinished = false;
  }
  cookingActive = active;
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
