#pragma once
// Display module (owner: display-ui). Owns the only TFT_eSPI instance and the sprites
// sprTimer, sprTarget, sprCurrent (all private to display_ui.cpp). Reads module getters only;
// never switches a relay and never writes a setting.
// Stage 4 (decision 58): status lines (heater, faults, BLE, timer/program finished), program view
// in the timer column, h:mm:ss from 100 min, rounded temperatures, rendering at about 5 Hz.
// Decision 67: the sensor-difference status bit is not shown on the screen (BLE-only warning).
// Decision 72: while safetyIsEstopLatched() the fault line (current column) shows "STOP" first;
// other faults keep rotating with it every 1.5 s.

// Editable fields, in navigation order (declared only here; also used by input.*).
enum SelectionField
{
  TIMER_POWER,
  TIMER_VALUE,
  TARGET_VALUE,
  TARGET_MODE,
  SELECTION_FIELD_COUNT
};

// Turns the backlight on (pinMode + HIGH on LCD_BL). Call right after Serial.begin().
void displayUiBacklightOn();

// tft.init, rotation 1, fillScreen, creates the 3 sprites, draws the static UI. Call after sensors init.
void displayUiInit();

// G4: if TIMER_VALUE is selected while the timer is OFF (switched OFF by BLE or a reset), moves the
// selection to TIMER_POWER. Then toggles the visibility of the selected field every
// SELECTION_BLINK_MS and requests a render on each toggle.
// Decision 66 (option A): while cooking there is no blink (the selected field stays visible),
// except for 5 s after the last displayUiNoteUserActivity(); a START closes that window at once.
// When stopped it blinks as before.
void displayUiUpdateBlink();

// Decision 66: called by input.* on an accepted navigation or edit press (SW1-SW4, long-press
// repeats). While cooking it allows the selection blink for the next 5 s.
void displayUiNoteUserActivity();

// First syncs the background colour with timerIsCookingActive() (calls displayUiSetCookingColor()
// only if the cooking state changed without a button, e.g. the timer reached 0; E4).
// Requests a static redraw when programIsRunning() changed (timer column header "Timer"/"Program").
// Then redraws the static grid and headers if a redraw was requested, and clears the request.
void displayUiRedrawIfNeeded();

// Renders the timer, target and current columns (reads module getters), at most every 200 ms
// (E11) or at once after a selection change, a blink toggle or a static redraw. No String objects.
// While a program runs: the timer column shows step x/N, step remaining and HOLDING/TO TARGET,
// and the target column shows the step target (no blinking: button edits are ignored then).
// Decision 66: with the relay OFF, no fault and thermostatIsTargetReached(), the target status line
// shows "AT TARGET OFF" (green; "AT TARGET" if it does not fit). While cooking with the timer ON
// but timerIsCountdownArmed() false ("no timer" run), the time row shows "--:--".
// Stage 3 (decision 52): while bleServiceGetPairingPasskey() is true, shows a full-screen
// pairing PIN overlay instead (drawn only when it appears or the passkey changes) with a compact
// "ERR: <fault>" line that is redrawn when the fault changes; when the overlay ends, the static UI
// and the columns are redrawn in the same call.
void displayUiRender();

// Sets the background color for the cooking state and requests a redraw on EVERY call (was updateCookingDisplayColor).
void displayUiSetCookingColor(bool active);

// Returns the currently selected field.
SelectionField displayUiGetSelectedField();

// Selects a field, makes it visible, restarts the blink period and requests a render.
void displayUiSelectField(SelectionField field);
