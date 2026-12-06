// HEAT control with hysteresis (decision 45). Owner: control-logic.
// Never touches a relay pin: safety.* reads thermostatGetRequest() and drives the output.
#include <Arduino.h>
#include <math.h>
#include "thermostat.h"
#include "config_store.h"
#include "sensors.h"
#include "timer.h"
#include "program.h"

static ThermostatRequest request = THERMOSTAT_OFF_NOW;
static bool heatDemand = false; // hysteresis memory: true between "ON threshold reached" and "target reached"

void thermostatUpdate()
{
  // Decision 50: while a program runs, the current step's target is the effective target.
  // (programGetTargetC() is NAN when no program runs; the NaN guard below then requests OFF_NOW.)
  float target = programIsRunning() ? programGetTargetC() : configGetTargetTemp();
  float hysteresis = configGetHysteresisC();

  // Not a range check (config_store validates ranges): only refuses to compare against NaN,
  // because every comparison with NaN is false and would freeze the previous state.
  bool settingsUsable = !isnan(target) && !isnan(hysteresis);

  if (!timerIsCookingActive() || timerIsFinished() || !configGetIsHot() || !sensorsOk() || !settingsUsable)
  {
    // COLD = all outputs OFF (decision 45, no cooler). Forget the demand so a restart begins OFF.
    heatDemand = false;
    request = THERMOSTAT_OFF_NOW;
    return;
  }

  float average = sensorsGetCurrentTemp();
  if (isnan(average))
  {
    // sensorsOk() already implies a valid average; kept as a second guard.
    heatDemand = false;
    request = THERMOSTAT_OFF_NOW;
    return;
  }

  if (average <= target - hysteresis)
  {
    heatDemand = true;
  }
  else if (average >= target)
  {
    heatDemand = false;
  }
  // Between target - hysteresis and target: keep heatDemand.

  request = heatDemand ? THERMOSTAT_ON : THERMOSTAT_OFF;
}

ThermostatRequest thermostatGetRequest()
{
  return request;
}
