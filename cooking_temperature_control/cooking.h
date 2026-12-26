#pragma once
// One START/STOP path for buttons and BLE (decision 52). Owner: control-logic.
// Never touches a relay pin and never calls display code: the display follows
// timerIsCookingActive() itself (displayUiRedrawIfNeeded()); the caller handles its own redraw.
// Loop task only (setup()/loop(); BLE applies its queued commands from bleServiceUpdate()).
#include <stdint.h>

enum CookingResult : uint8_t { COOKING_OK = 0, COOKING_BUSY, COOKING_NO_PROGRAM };

// Manual START.
//  - The software E-stop is latched (safetyIsEstopLatched(), decisions 69, 72): COOKING_BUSY,
//    nothing changes (checked first).
//  - A program runs: COOKING_BUSY, nothing changes.
//  - Already cooking manually: COOKING_OK, nothing changes (remaining time and the current
//    second are kept).
//  - Otherwise: cooking active (remaining = timer duration setting, "timer finished" cleared)
//    and the one-second timestamp restarts if the timer is ON; COOKING_OK. Same as the SW5
//    START of Stage 2 (timerSetCookingActive(true) + timerInitializeForCooking()).
CookingResult cookingStartManual();

// STOP: stops any running program and cooking, always, immediately (the thermostat requests
// THERMOSTAT_OFF_NOW in the same loop() pass, so safety switches the heater OFF without
// waiting for the minimum ON time). Safe to call when nothing runs.
void cookingStop();

// Starts the program stored in config_store at step 0 (programStart(), program.h rules: takes
// over manual cooking; a running program restarts at step 0). COOKING_NO_PROGRAM if no program
// is stored (nothing changes). COOKING_BUSY while the software E-stop is latched (checked first,
// nothing changes; decisions 69, 72).
CookingResult cookingStartProgram();

// True while cooking is active (manual or program).
bool cookingIsActive();
