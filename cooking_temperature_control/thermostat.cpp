// HEAT / COOL control with hysteresis (decisions 45, 62, 64). Owner: control-logic.
// Never touches a relay pin: safety.* reads thermostatGetRequest() and drives the output.
#include <Arduino.h>
#include <math.h>
#include "thermostat.h"
#include "config_store.h"
#include "sensors.h"
#include "timer.h"
#include "program.h"

static ThermostatRequest request = THERMOSTAT_OFF_NOW;
static bool demand = false;     // hysteresis memory: true between "ON threshold reached" and "target reached"
static bool demandIsHot = true; // the mode the demand memory belongs to

void thermostatUpdate()
{
  bool isHot = configGetIsHot();

  // Mode changed: forget the demand and request an immediate OFF for this pass (decision 64).
  if (isHot != demandIsHot)
  {
    demandIsHot = isHot;
    demand = false;
    request = THERMOSTAT_OFF_NOW;
    return;
  }

  // Decision 50: while a program runs, the current step's target is the effective target.
  // (programGetTargetC() is NAN when no program runs; the NaN guard below then requests OFF_NOW.)
  float target = programIsRunning() ? programGetTargetC() : configGetTargetTemp();
  float hysteresis = isHot ? configGetHeatHysteresisC() : configGetCoolHysteresisC();

  // Not a range check (config_store validates ranges): only refuses to compare against NaN,
  // because every comparison with NaN is false and would freeze the previous state.
  bool settingsUsable = !isnan(target) && !isnan(hysteresis);

  if (!timerIsCookingActive() || timerIsFinished() || !sensorsOk() || !settingsUsable)
  {
    // Forget the demand so a restart begins OFF.
    demand = false;
    request = THERMOSTAT_OFF_NOW;
    return;
  }

  float average = sensorsGetCurrentTemp();
  if (isnan(average))
  {
    // sensorsOk() already implies a valid average; kept as a second guard.
    demand = false;
    request = THERMOSTAT_OFF_NOW;
    return;
  }

  if (isHot)
  {
    if (average <= target - hysteresis)
    {
      demand = true;
    }
    else if (average >= target)
    {
      demand = false;
    }
    // Between target - hysteresis and target: keep the demand.
    request = demand ? THERMOSTAT_HEAT_ON : THERMOSTAT_OFF;
  }
  else
  {
    if (average >= target + hysteresis)
    {
      demand = true;
    }
    else if (average <= target)
    {
      demand = false;
    }
    // Between target and target + hysteresis: keep the demand.
    request = demand ? THERMOSTAT_COOL_ON : THERMOSTAT_OFF;
  }
}

ThermostatRequest thermostatGetRequest()
{
  return request;
}
