// Cooking / brewing temperature controller for the LilyGO T-Display-S3.
// setup() and loop() only call each module's init/update functions, in the order documented in
// docs/architecture.md. Owner of this file: control-logic.
//
// Modules (owner):
//   pins.h          - GPIO assignments (hardware-pins)
//   safety.*        - relay driver, hard limits, lockout, watchdog (control-logic)
//   config_store.*  - settings: target temperature, hysteresis, HOT/COLD (config-store)
//   sensors.*       - DS18B20 non-blocking reads by address, fault detection (control-logic)
//   timer.*         - cooking state and countdown (control-logic)
//   thermostat.*    - HEAT hysteresis control, requests the heater state (control-logic)
//   display_ui.*    - TFT, sprites, rendering (display-ui)
//   input.*         - ADKeyboard buttons (display-ui)
//
// Watchdog: the core's loop task feeds the task watchdog before every loop() pass once
// safetyEnableWatchdog() armed it (core 3.3.11 main.cpp), so loop() does not call feedLoopWDT().

#include "safety.h"
#include "display_ui.h"
#include "input.h"
#include "sensors.h"
#include "timer.h"
#include "thermostat.h"

void setup()
{
  safetyInit();              // FIRST: both relay pins inactive before anything else
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // G3: never block loop() on USB-CDC writes when no host reads the port (decision 37)
  displayUiBacklightOn();
  inputInit();
  sensorsInit();
  displayUiInit();
  safetyEnableWatchdog();    // LAST: a hung loop() resets the chip into the all-relays-OFF state
}

void loop()
{
  inputUpdate();
  displayUiUpdateBlink();
  sensorsUpdate();
  timerUpdate();
  thermostatUpdate();
  safetyUpdate();            // applies the relay outputs
  displayUiRedrawIfNeeded();
  displayUiRender();
}
