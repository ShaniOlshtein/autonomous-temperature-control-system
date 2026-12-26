#pragma once
// HEAT / COOL control with hysteresis (decisions 45, 62, 64). Owner: control-logic.
// The thermostat only REQUESTS a relay state; safety.* decides and drives the ONE relay
// controlled relay (RELAY_HEATER_PIN, CH2), which switches whichever appliance is plugged in
// (decisions 62, 65).
// Settings (target, HOT/COLD mode, heat and cool hysteresis) are read from config_store on every tick.
// While a program runs (program.*), the target is the current step's target (decision 50).
//
// HEAT (configGetIsHot() == true):  ON at avg <= target - heat hysteresis, OFF at avg >= target.
// COOL (configGetIsHot() == false): ON at avg >= target + cool hysteresis, OFF at avg <= target.
// Between the two thresholds the previous demand is kept. The demand memory is reset when the mode
// changes, when cooking is not active, when the timer finished, on a sensor fault and on an
// unusable setting.

enum ThermostatRequest
{
  THERMOSTAT_OFF_NOW, // safety/user OFF: not cooking, timer finished, sensor fault, invalid setting,
                      // or the mode changed in this pass. Safety switches OFF immediately
                      // (ignores the minimum ON time).
  THERMOSTAT_OFF,     // normal hysteresis OFF (target reached, or inside the band while OFF).
                      // Safety respects SAFETY_MIN_ON_MS.
  THERMOSTAT_HEAT_ON, // HEAT demand: avg <= target - heat hysteresis (or inside the band while ON).
                      // Safety honours it only in HEAT mode; respects SAFETY_MIN_OFF_MS and the hard limits.
  THERMOSTAT_COOL_ON  // COOL demand: avg >= target + cool hysteresis (or inside the band while ON).
                      // Safety honours it only in COOL mode; respects SAFETY_MIN_OFF_COOL_MS and the hard limits.
};

// Called every loop() pass after sensorsUpdate(), timerUpdate() and programUpdate(), before safetyUpdate().
void thermostatUpdate();

// The request computed by the last thermostatUpdate(). THERMOSTAT_OFF_NOW before the first call.
ThermostatRequest thermostatGetRequest();

// Decision 66 ("target reached, power off" message and the short beep). True while cooking, the
// hysteresis OFF threshold was crossed (HEAT avg >= target, COOL avg <= target) and the relay is
// OFF (it may go OFF up to SAFETY_MIN_ON_MS later), and no lockout / wrong-direction fault is
// latched. Stays true while the temperature drifts inside the band with the relay OFF. False when
// the ON threshold is reached again, when the relay is ON, when cooking stops, on a fault, on a
// mode change and when the effective target changes (edit or next program step). Read only:
// never affects the request. Call after safetyUpdate() for the current pass.
bool thermostatIsTargetReached();
