// Cooking state and countdown timer (runtime state only). Owner: control-logic.
// Stage 1 (decision 45): E4 (timer at 0 stops cooking, sets "finished") and E3 (timer ON while
// cooking restarts the one-second timestamp). All other behavior unchanged from Stage 0.
// This module never calls display code.
#include <Arduino.h>
#include "timer.h"

static unsigned long previousMillis = 0;
static int remainingSeconds = 230;
static bool cookingActive = false;
static bool timerEnabled = false;
static bool timerFinished = false;

void timerUpdate()
{
  if (!cookingActive || !timerEnabled)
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
  // ASSUMPTION: this also applies when START is pressed with the timer ON at 00:00, or the time
  // is edited down to 0 while cooking (cooking would otherwise run with a timer stuck at 00:00).
  if (remainingSeconds <= 0)
  {
    cookingActive = false;
    timerFinished = true;
    Serial.println("Timer finished: cooking stopped");
  }
}

bool timerIsEnabled()
{
  return timerEnabled;
}

void timerToggleEnabled()
{
  timerEnabled = !timerEnabled;
  if (cookingActive)
  {
    previousMillis = millis(); // E3: the current second starts now
  }
}

int timerGetRemainingSeconds()
{
  return remainingSeconds;
}

void timerAddSeconds(int delta)
{
  remainingSeconds += delta;
  if (remainingSeconds < 0)
  {
    remainingSeconds = 0;
  }
}

bool timerIsCookingActive()
{
  return cookingActive;
}

void timerSetCookingActive(bool active)
{
  cookingActive = active;
  if (active)
  {
    timerFinished = false;
  }
}

void timerInitializeForCooking()
{
  if (timerEnabled)
  {
    previousMillis = millis();
  }
}

bool timerIsFinished()
{
  return timerFinished;
}
