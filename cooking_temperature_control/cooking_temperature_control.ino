// Cooking / brewing temperature controller for the LilyGO T-Display-S3.
// setup() and loop() only call each module's init/update functions, in the order documented in
// docs/architecture.md. Owner of this file: control-logic.
//
// Modules (owner):
//   pins.h          - GPIO assignments (hardware-pins)
//   safety.*        - relay driver, hard limits, lockout, watchdog (control-logic)
//   config_store.*  - settings (target, HOT/COLD, hysteresis, timer duration/enabled, program), NVS (config-store)
//   sensors.*       - DS18B20 non-blocking reads by address, fault detection (control-logic)
//   timer.*         - cooking state and countdown (remaining time; runtime only) (control-logic)
//   program.*       - runs the stored program (step targets and holds) (control-logic)
//   thermostat.*    - HEAT hysteresis control, requests the heater state (control-logic)
//   cooking.*       - one START/STOP path for buttons and BLE (control-logic)
//   buzzer.*        - active buzzer alerts: alarm on faults/timer/program end, beep at target (control-logic)
//   display_ui.*    - TFT, sprites, rendering (display-ui)
//   input.*         - ADKeyboard buttons (display-ui)
//   ble_service.*   - BLE GATT service; queues writes, applies them in bleServiceUpdate() (ble-service)
//   serial_cmd.*    - UART (USB CDC) text commands and periodic STATUS report, docs/uart_spec.md (control-logic)
//
// Watchdog: the core's loop task feeds the task watchdog before every loop() pass once
// safetyEnableWatchdog() armed it (core 3.3.11 main.cpp), so loop() does not call feedLoopWDT().

#include "safety.h"
#include "config_store.h"
#include "display_ui.h"
#include "input.h"
#include "sensors.h"
#include "timer.h"
#include "program.h"
#include "thermostat.h"
#include "ble_service.h"
#include "buzzer.h"
#include "serial_cmd.h"

void setup()
{
  safetyInit();              // FIRST: both relay pins inactive before anything else
  buzzerInit();              // buzzer pin inactive as early as possible (decision 66)
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // G3: never block loop() on USB-CDC writes when no host reads the port (decision 37)
  configInit();              // settings from NVS before any reader (decision 50)
  serialCmdInit();           // UART command line buffer, REPORT ON (decision 74); prints nothing
  displayUiBacklightOn();
  inputInit();
  sensorsInit();
  displayUiInit();
  bleServiceInit();          // decision 52: BLEDevice::init blocks (relays already OFF), so before the watchdog is armed
  safetyEnableWatchdog();    // LAST: a hung loop() resets the chip into the all-relays-OFF state
}

void loop()
{
  safetyEstopUpdate();       // FIRST: software E-stop request from the ISR => relay OFF + latch (decisions 69, 72; NOT a certified E-stop)
  inputUpdate();
  configUpdate();            // deferred NVS save (CONFIG_SAVE_DELAY_MS after the last change)
  bleServiceUpdate();        // applies queued BLE writes/commands before timer/program/thermostat in this pass
  serialCmdUpdate();         // UART commands (<= 64 bytes per pass) and STATUS report; same START/STOP/settings paths as BLE (decision 74)
  displayUiUpdateBlink();
  sensorsUpdate();
  timerUpdate();
  programUpdate();           // after the timer, before the thermostat (uses the step target)
  thermostatUpdate();
  safetyUpdate();            // applies the relay outputs
  buzzerUpdate();            // alerts from this pass's final state; never affects the relays (decision 66)
  displayUiRedrawIfNeeded();
  displayUiRender();
}
