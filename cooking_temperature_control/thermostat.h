#pragma once
// HEAT control with hysteresis (decision 45). Owner: control-logic.
// The thermostat only REQUESTS a heater state; safety.* decides and drives the relay.
// Settings (target, hysteresis, HOT/COLD) are read from config_store on every tick.
// While a program runs (program.*), the target is the current step's target (decision 50).

enum ThermostatRequest
{
  THERMOSTAT_OFF_NOW, // safety/user OFF: not cooking, COLD mode, sensor fault, timer finished, invalid setting.
                      // Safety switches OFF immediately (ignores the minimum ON time).
  THERMOSTAT_OFF,     // normal hysteresis OFF (avg >= target, or inside the band while OFF).
                      // Safety respects SAFETY_MIN_ON_MS.
  THERMOSTAT_ON       // avg <= target - hysteresis (or inside the band while ON).
                      // Safety respects SAFETY_MIN_OFF_MS and the hard limit.
};

// Called every loop() pass after sensorsUpdate(), timerUpdate() and programUpdate(), before safetyUpdate().
// Request ON when cooking is active, mode is HOT, sensors are OK and avg <= target - hysteresis;
// request OFF when avg >= target; between the two, keep the previous request.
void thermostatUpdate();

// The request computed by the last thermostatUpdate(). THERMOSTAT_OFF_NOW before the first call.
ThermostatRequest thermostatGetRequest();
