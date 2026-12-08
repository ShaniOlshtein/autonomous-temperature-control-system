// Program runner (decisions 47, 50). Owner: control-logic. See program.h for the rules.
// Never touches a relay pin.
#include <Arduino.h>
#include <math.h>
#include "program.h"
#include "config_store.h"
#include "sensors.h"
#include "timer.h"

static ProgramStep steps[CONFIG_PROGRAM_MAX_STEPS]; // copy taken at programStart()
static uint8_t stepCount = 0;
static uint8_t stepIndex = 0;
static bool running = false;
static bool holding = false;
static bool finished = false;
static unsigned long holdStartMs = 0;

static float stepTargetC(uint8_t index)
{
  return steps[index].targetDeciC / 10.0f;
}

// True when the stored program differs from the copy taken at start (changed or cleared).
static bool storedProgramChanged()
{
  ProgramStep now[CONFIG_PROGRAM_MAX_STEPS];
  uint8_t n = configGetProgram(now, CONFIG_PROGRAM_MAX_STEPS);
  if (n != stepCount)
  {
    return true;
  }
  for (uint8_t i = 0; i < n; i++)
  {
    if (now[i].targetDeciC != steps[i].targetDeciC || now[i].holdS != steps[i].holdS)
    {
      return true;
    }
  }
  return false;
}

static void printStep()
{
  Serial.printf("Program step %u/%u: target %.1f C, hold %lu s (starts when the target band is reached)\n",
                (unsigned)(stepIndex + 1), (unsigned)stepCount, stepTargetC(stepIndex),
                (unsigned long)steps[stepIndex].holdS);
}

bool programStart()
{
  ProgramStep tmp[CONFIG_PROGRAM_MAX_STEPS];
  uint8_t n = configGetProgram(tmp, CONFIG_PROGRAM_MAX_STEPS);
  if (n == 0 || n > CONFIG_PROGRAM_MAX_STEPS)
  {
    Serial.println("Program: no program stored, not started");
    return false;
  }
  for (uint8_t i = 0; i < n; i++)
  {
    steps[i] = tmp[i];
  }
  stepCount = n;
  stepIndex = 0;
  holding = false;
  finished = false;
  running = true;
  timerSetCookingActive(true);
  timerInitializeForCooking();
  Serial.printf("Program started: %u steps\n", (unsigned)stepCount);
  printStep();
  return true;
}

void programStop()
{
  if (!running)
  {
    return;
  }
  running = false;
  holding = false;
  timerSetCookingActive(false);
  Serial.println("Program stopped: cooking stopped");
}

void programUpdate()
{
  if (!running)
  {
    // A manual START after a finished program clears the finished flag.
    if (finished && timerIsCookingActive())
    {
      finished = false;
    }
    return;
  }

  // Cooking stopped by anything else (STOP button, BLE, lockout logic, ...): the program stops.
  if (!timerIsCookingActive())
  {
    running = false;
    holding = false;
    Serial.println("Program stopped: cooking was stopped");
    return;
  }

  // Stored program changed or cleared while running: stop program and cooking (safe).
  if (storedProgramChanged())
  {
    running = false;
    holding = false;
    timerSetCookingActive(false);
    Serial.println("Program stopped: stored program changed; cooking stopped");
    return;
  }

  unsigned long now = millis();

  if (!holding)
  {
    float average = sensorsGetCurrentTemp(); // NAN on any sensor fault => hold does not start
    // Decision 64: HEAT starts the hold at avg >= target - heat hysteresis,
    // COOL at avg <= target + cool hysteresis.
    bool isHot = configGetIsHot();
    float hysteresis = isHot ? configGetHeatHysteresisC() : configGetCoolHysteresisC();
    float target = stepTargetC(stepIndex);
    bool reached = isHot ? (average >= target - hysteresis) : (average <= target + hysteresis);
    if (!isnan(average) && !isnan(hysteresis) && reached)
    {
      holding = true;
      holdStartMs = now;
      Serial.printf("Program step %u/%u: target reached (avg=%.2f), hold %lu s started\n",
                    (unsigned)(stepIndex + 1), (unsigned)stepCount, average,
                    (unsigned long)steps[stepIndex].holdS);
    }
  }

  // Hold counts on millis(), so it keeps counting during a sensor fault.
  // holdS <= CONFIG_PROGRAM_HOLD_MAX_S (359999): holdS * 1000 fits uint32.
  if (holding && (unsigned long)(now - holdStartMs) >= steps[stepIndex].holdS * 1000UL)
  {
    if (stepIndex + 1 < stepCount)
    {
      stepIndex++;
      holding = false;
      printStep();
    }
    else
    {
      running = false;
      holding = false;
      finished = true;
      timerSetCookingActive(false);
      Serial.println("Program finished: cooking stopped");
    }
  }
}

bool programIsRunning()
{
  return running;
}

uint8_t programGetStepIndex()
{
  return stepIndex;
}

uint8_t programGetStepCount()
{
  if (running || finished)
  {
    return stepCount;
  }
  return configGetProgram(nullptr, 0);
}

bool programIsHolding()
{
  return holding;
}

uint32_t programGetStepRemainingS()
{
  if (!running)
  {
    return 0;
  }
  uint32_t holdMs = steps[stepIndex].holdS * 1000UL;
  if (!holding)
  {
    return steps[stepIndex].holdS;
  }
  uint32_t elapsed = (uint32_t)(millis() - holdStartMs);
  if (elapsed >= holdMs)
  {
    return 0;
  }
  return (holdMs - elapsed + 999UL) / 1000UL;
}

bool programIsFinished()
{
  return finished;
}

float programGetTargetC()
{
  if (!running)
  {
    return NAN;
  }
  return stepTargetC(stepIndex);
}
