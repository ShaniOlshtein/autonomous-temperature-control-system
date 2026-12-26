// One START/STOP path for buttons and BLE (decision 52). Owner: control-logic. See cooking.h.
// Never touches a relay pin, never calls display code.
#include <Arduino.h>
#include "cooking.h"
#include "timer.h"
#include "program.h"
#include "safety.h"

CookingResult cookingStartManual()
{
  if (safetyIsEstopLatched())
  {
    Serial.println("Cooking: manual START refused (STOP latched)");
    return COOKING_BUSY; // decisions 69, 72: no START from any source while the software E-stop is latched
  }
  if (programIsRunning())
  {
    Serial.println("Cooking: manual START refused (program running)");
    return COOKING_BUSY;
  }
  if (timerIsCookingActive())
  {
    return COOKING_OK; // already cooking manually: no change
  }
  timerSetCookingActive(true);
  timerInitializeForCooking();
  Serial.println("Cooking: manual START");
  return COOKING_OK;
}

void cookingStop()
{
  programStop();                // stops a running program and cooking; no-op if none runs
  timerSetCookingActive(false); // manual cooking (or already stopped): always stopped
  Serial.println("Cooking: STOP");
}

CookingResult cookingStartProgram()
{
  if (safetyIsEstopLatched())
  {
    Serial.println("Cooking: program START refused (STOP latched)");
    return COOKING_BUSY; // decisions 69, 72
  }
  return programStart() ? COOKING_OK : COOKING_NO_PROGRAM;
}

bool cookingIsActive()
{
  return timerIsCookingActive();
}
