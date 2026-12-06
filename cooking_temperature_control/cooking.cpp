// One START/STOP path for buttons and BLE (decision 52). Owner: control-logic. See cooking.h.
// Never touches a relay pin, never calls display code.
#include <Arduino.h>
#include "cooking.h"
#include "timer.h"
#include "program.h"

CookingResult cookingStartManual()
{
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
  return programStart() ? COOKING_OK : COOKING_NO_PROGRAM;
}

bool cookingIsActive()
{
  return timerIsCookingActive();
}
