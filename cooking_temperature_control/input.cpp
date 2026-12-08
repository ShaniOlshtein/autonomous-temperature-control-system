// input.cpp — ADKeyboard input module (owner: display-ui).
// Stage 0: code moved from cooking_temperature_control.ino (decision 15).
// Stage 4 (decisions 49, 58): SW5 START on a short-press release, STOP on a hold (E1); the ADC
// value is printed only when the debounced button changes (E10); while a program runs SW1-SW4
// are ignored (the program owns the target); G4 guard for the hidden timer value.
// Decision 61: external START/STOP button on START_STOP_BUTTON_PIN, same behaviour as SW5.
// Decision 66: every debounced press (SW1-SW5, external button) first calls buzzerSilence(); a press
// that silenced a sounding long alarm is consumed (no navigation, no edit, no START arming), but a
// STOP hold from that same press still fires. Accepted SW1-SW4 presses call displayUiNoteUserActivity().
// Buttons only write state/settings through cooking.*, timer.* and config_store.* setters; never relays.
#include <Arduino.h>
#include "pins.h"
#include "input.h"
#include "display_ui.h"
#include "timer.h"
#include "config_store.h"
#include "cooking.h"
#include "program.h"
#include "buzzer.h"

static unsigned long lastAdKeyDebounceMillis = 0;
static int lastAdKeyReading = 0;
static int adKeyState = 0;
static int lastAdcValue = 0;
static const unsigned long ADKEY_DEBOUNCE_MS = 35;
static const unsigned long LONG_PRESS_MS = 600;
static const unsigned long LONG_PRESS_REPEAT_MS = 250;
static const unsigned long SW5_STOP_PRESS_MS = 1200;
static unsigned long actionPressMillis = 0;
static unsigned long lastLongActionMillis = 0;
static bool longActionStarted = false;
// True only while the SW2/SW3 press that is held was accepted (not ignored during a program),
// so a program ending during the hold cannot start long-press edits.
static bool actionPressAccepted = false;
static unsigned long sw5PressMillis = 0;
static bool sw5LongPressHandled = false;
// N1 (qa-safety): START only from a press that began after "no button" was stable for at least
// SW5_START_IDLE_MS. Blocks a START from an ADC dropout during a STOP hold (SW5 is flaky, G1) and
// from a quick re-press right after a STOP. STOP (SW5_STOP_PRESS_MS hold) is not affected.
static const unsigned long SW5_START_IDLE_MS = 300;
// When the debounced state last became 0 (no button). Contact bounce shorter than
// ADKEY_DEBOUNCE_MS does not reset it. The first inputUpdate() sets it to millis() so a button
// held at boot is not armed (fail safe: no START from a press that began during boot).
static unsigned long debouncedIdleStartMillis = 0;
static bool idleStartInitialised = false;
static bool sw5StartArmed = false; // the current debounced SW5 press may fire START

// Decision 61: external START/STOP push button (START_STOP_BUTTON_PIN, INPUT_PULLUP).
// Independent state machine with the same rules as SW5 (START on a short-press release after the
// 300 ms idle guard, STOP at a 1.2 s hold). Cross-source rule: a press is armed for START only if
// the other source (ADKeyboard / external button) is idle when it begins; any press of the other
// source while it is held disarms it; START also needs the other source idle at release; a STOP
// from either source disarms both.
static const unsigned long EXT_BUTTON_DEBOUNCE_MS = 40;
static bool extLastReading = false;         // raw reading (true = pressed)
static unsigned long extDebounceMillis = 0;
static bool extPressed = false;             // debounced state (true = pressed)
static unsigned long extPressMillis = 0;
static bool extStopHandled = false;
static bool extStartArmed = false;
// Same fail safe as SW5: idle time counts from the first poll, so a button held (or stuck) at
// boot is never armed for START.
static unsigned long extIdleStartMillis = 0;
static bool extIdleInitialised = false;

static void moveSelection(int direction)
{
  int nextField = static_cast<int>(displayUiGetSelectedField()) + direction;

  if (nextField < 0)
  {
    nextField = SELECTION_FIELD_COUNT - 1;
  }
  else if (nextField >= SELECTION_FIELD_COUNT)
  {
    nextField = 0;
  }

  // Decision 38: TIMER_VALUE is not drawn while the timer is OFF, so skip it.
  if (nextField == TIMER_VALUE && !timerIsEnabled())
  {
    nextField += direction;

    if (nextField < 0)
    {
      nextField = SELECTION_FIELD_COUNT - 1;
    }
    else if (nextField >= SELECTION_FIELD_COUNT)
    {
      nextField = 0;
    }
  }

  displayUiSelectField(static_cast<SelectionField>(nextField));
}

static int readAdKey()
{
  int adcValue = analogRead(ADKEY_OUT_PIN);
  lastAdcValue = adcValue;

  if (adcValue <= 300)
  {
    return 1; // SW1: approximately 0 ohms
  }
  if (adcValue <= 950)
  {
    return 2; // SW2: approximately 2 kohms
  }
  if (adcValue <= 2250)
  {
    return 3; // SW3: measured approximately 1703 (2026-11-22)
  }
  if (adcValue <= 3000)
  {
    return 4; // SW4: measured approximately 2664
  }
  if (adcValue <= 3400)
  {
    return 5; // SW5: approximately 20 kohms
  }
  return 0; // No button pressed
}

static void changeSelectedValue(int direction, bool largeStep)
{
  if (displayUiGetSelectedField() == TIMER_POWER)
  {
    timerToggleEnabled();
  }
  else if (displayUiGetSelectedField() == TIMER_VALUE)
  {
    // G4: never change the hidden timer value (the timer was switched OFF by another writer).
    if (!timerIsEnabled())
    {
      return;
    }
    int step = largeStep ? 60 : 1;
    timerAddSeconds(direction * step);
  }
  else if (displayUiGetSelectedField() == TARGET_VALUE)
  {
    float step = largeStep ? 5.0 : 1.0;
    configSetTargetTemp(configGetTargetTemp() + direction * step);
  }
  else if (displayUiGetSelectedField() == TARGET_MODE)
  {
    configSetIsHot(!configGetIsHot());
  }
}

static void handleActionButton(int button)
{
  if (button != 2 && button != 3)
  {
    return;
  }

  int direction = button == 2 ? -1 : 1;
  changeSelectedValue(direction, false);
  actionPressMillis = millis();
  lastLongActionMillis = actionPressMillis;
  longActionStarted = false;
  actionPressAccepted = true;
}

// E1 (decision 49): START fires when SW5 (or the external button, decision 61) is released
// before SW5_STOP_PRESS_MS. `source` is only used for the log line.
static void handleStartPress(const char *source)
{
  Serial.print(source);
  Serial.println(" short press: START");
  // Stage 3 (decision 52): one START path shared with BLE.
  // E2 fix (ASSUMPTION, Lead): repaint only on a real stopped -> cooking change, not on a press
  // while already cooking (or while a program runs, COOKING_BUSY).
  bool wasActive = cookingIsActive();
  CookingResult r = cookingStartManual();
  if (r == COOKING_OK && !wasActive)
  {
    displayUiSetCookingColor(true);
  }
}

// STOP fires while SW5 (or the external button) is still held, once the hold reaches
// SW5_STOP_PRESS_MS. Always works, also while a program runs. The release that follows does
// nothing. Decision 61: a STOP from either source disarms START on both sources.
static void handleStopHold(const char *source)
{
  Serial.print(source);
  Serial.println(" long press: STOP");
  sw5StartArmed = false;
  extStartArmed = false;
  cookingStop();
  displayUiSetCookingColor(false);
}

static void updateLongPress()
{
  if (adKeyState == 5)
  {
    if (!sw5LongPressHandled && millis() - sw5PressMillis >= SW5_STOP_PRESS_MS)
    {
      handleStopHold("SW5");
      sw5LongPressHandled = true;
    }
    return;
  }

  if (adKeyState != 2 && adKeyState != 3)
  {
    return;
  }

  // Decision 58: no edits while a program runs.
  if (!actionPressAccepted || programIsRunning())
  {
    return;
  }

  if (displayUiGetSelectedField() != TIMER_VALUE && displayUiGetSelectedField() != TARGET_VALUE)
  {
    return;
  }

  unsigned long now = millis();
  if (now - actionPressMillis < LONG_PRESS_MS)
  {
    return;
  }

  if (!longActionStarted || now - lastLongActionMillis >= LONG_PRESS_REPEAT_MS)
  {
    int direction = adKeyState == 2 ? -1 : 1;
    changeSelectedValue(direction, true);
    displayUiNoteUserActivity();
    lastLongActionMillis = now;
    longActionStarted = true;
  }
}

// Decision 61: debounce and handle the external START/STOP button. A stuck-pressed input acts as
// a held button: STOP once at SW5_STOP_PRESS_MS, never START (not armed from boot, and the
// release of a STOP hold does nothing).
static void updateExtButton(unsigned long now)
{
  bool reading = digitalRead(START_STOP_BUTTON_PIN) == START_STOP_BUTTON_ACTIVE_LEVEL;

  if (!extIdleInitialised)
  {
    extIdleStartMillis = now;
    extIdleInitialised = true;
  }

  if (reading != extLastReading)
  {
    extDebounceMillis = now;
    extLastReading = reading;
  }

  if (now - extDebounceMillis >= EXT_BUTTON_DEBOUNCE_MS && reading != extPressed)
  {
    extPressed = reading;
    Serial.println(extPressed ? "Ext button: pressed" : "Ext button: released");

    if (extPressed)
    {
      extPressMillis = now;
      extStopHandled = false;
      // Decision 66: silence the buzzer first; a press that silenced a long alarm is never armed
      // for START (the STOP hold below still works).
      bool silenced = buzzerSilence();
      if (silenced)
      {
        Serial.println("Ext button: alarm silenced (press consumed)");
      }
      // Armed only after the button's own 300 ms idle guard and with the ADKeyboard idle.
      extStartArmed = !silenced && (adKeyState == 0) && (now - extIdleStartMillis >= SW5_START_IDLE_MS);
      if (sw5StartArmed)
      {
        sw5StartArmed = false;
        Serial.println("SW5 START disarmed (Ext button pressed)");
      }
    }
    else
    {
      if (!extStopHandled && extStartArmed && adKeyState == 0)
      {
        handleStartPress("Ext button");
      }
      else if (!extStopHandled)
      {
        Serial.println("Ext button release ignored (START not armed)");
      }
      extStopHandled = false;
      extStartArmed = false;
      extIdleStartMillis = now;
    }
  }

  // STOP while held; never blocked by the other source or by a running program.
  if (extPressed && !extStopHandled && now - extPressMillis >= SW5_STOP_PRESS_MS)
  {
    handleStopHold("Ext button");
    extStopHandled = true;
  }
}

void inputInit()
{
  pinMode(ADKEY_OUT_PIN, INPUT);
  analogSetPinAttenuation(ADKEY_OUT_PIN, ADC_11db);
  // Decision 61: external button to GND, internal pull-up, active level from pins.h.
  pinMode(START_STOP_BUTTON_PIN, INPUT_PULLUP);
}

void inputUpdate()
{
  unsigned long now = millis();
  int adKeyReading = readAdKey();

  // N1 fail safe: idle time counts from the first poll, not from boot (setup() after inputInit()
  // can take longer than SW5_START_IDLE_MS), so a SW5 held at boot is not armed for START.
  if (!idleStartInitialised)
  {
    debouncedIdleStartMillis = now;
    idleStartInitialised = true;
  }

  if (adKeyReading != lastAdKeyReading)
  {
    lastAdKeyDebounceMillis = now;
    lastAdKeyReading = adKeyReading;
  }

  if (now - lastAdKeyDebounceMillis >= ADKEY_DEBOUNCE_MS && adKeyReading != adKeyState)
  {
    int previousState = adKeyState;
    adKeyState = adKeyReading;
    actionPressAccepted = false; // set again by handleActionButton() for an accepted SW2/SW3 press

    // E10: one line per debounced change (replaces the 250 ms ADC debug line); the raw value
    // is kept for measuring the ladder (open questions G1, G2).
    Serial.print("Button state: SW");
    Serial.print(adKeyState);
    Serial.print(" ADC=");
    Serial.println(lastAdcValue);

    // E1: SW5 released (to any other state) before the STOP hold time => START.
    if (previousState == 5)
    {
      // Decision 61: START also needs the external button idle at release.
      if (!sw5LongPressHandled && sw5StartArmed && !extPressed)
      {
        handleStartPress("SW5");
      }
      else if (!sw5LongPressHandled)
      {
        Serial.println("SW5 release ignored (START not armed)");
      }
      sw5PressMillis = 0;
      sw5LongPressHandled = false;
      sw5StartArmed = false;
    }

    // Decision 61: any ADKeyboard press disarms a held external button's START.
    if (adKeyState != 0 && extStartArmed)
    {
      extStartArmed = false;
      Serial.println("Ext button START disarmed (ADKeyboard pressed)");
    }

    // Decision 66: any debounced press (SW1-SW5) silences the buzzer first, also while a program
    // runs. A press that silenced a sounding long alarm does nothing else, except that a SW5 hold
    // still reaches STOP (its timing starts below; START is not armed).
    bool silenced = false;
    if (adKeyState >= 1 && adKeyState <= 5)
    {
      silenced = buzzerSilence();
      if (silenced)
      {
        Serial.println("Buttons: alarm silenced (press consumed)");
      }
    }

    bool editsBlocked = programIsRunning();
    if (adKeyState == 5)
    {
      sw5PressMillis = now;
      sw5LongPressHandled = false;
      // Decision 61: also requires the external button idle at press start.
      sw5StartArmed = !silenced && (previousState == 0)
                      && (now - debouncedIdleStartMillis >= SW5_START_IDLE_MS) && !extPressed;
    }
    else if (silenced)
    {
      // Consumed: no navigation, no edit (actionPressAccepted stays false, so no long-press edits).
    }
    else if (editsBlocked && adKeyState >= 1 && adKeyState <= 4)
    {
      // Decision 58: the program owns the target; SW1-SW4 do nothing while it runs.
      Serial.println("Buttons: ignored (program running)");
    }
    else if (adKeyState == 1)
    {
      moveSelection(-1);
      displayUiNoteUserActivity();
    }
    else if (adKeyState == 4)
    {
      moveSelection(1);
      displayUiNoteUserActivity();
    }
    else if (adKeyState == 2 || adKeyState == 3)
    {
      handleActionButton(adKeyState);
      displayUiNoteUserActivity();
    }
    else if (adKeyState == 0)
    {
      debouncedIdleStartMillis = now;
      longActionStarted = false;
    }
  }

  updateLongPress();
  updateExtButton(now);
}
