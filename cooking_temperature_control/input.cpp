// input.cpp — ADKeyboard input module (owner: display-ui).
// Stage 0: code moved from cooking_temperature_control.ino (decision 15).
// Stage 4 (decisions 49, 58): SW5 START on a short-press release, STOP on a hold (E1); the ADC
// value is printed only when the debounced button changes (E10); while a program runs SW1-SW4
// are ignored (the program owns the target); G4 guard for the hidden timer value.
// Buttons only write state/settings through cooking.*, timer.* and config_store.* setters; never relays.
#include <Arduino.h>
#include "pins.h"
#include "input.h"
#include "display_ui.h"
#include "timer.h"
#include "config_store.h"
#include "cooking.h"
#include "program.h"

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

// E1 (decision 49): START fires when SW5 is released before SW5_STOP_PRESS_MS.
static void handleSw5ShortPress()
{
  Serial.println("SW5 short press: START");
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

// STOP fires while SW5 is still held, once the hold reaches SW5_STOP_PRESS_MS. Always works,
// also while a program runs. The release that follows does nothing.
static void handleSw5LongPress()
{
  Serial.println("SW5 long press: STOP");
  cookingStop();
  displayUiSetCookingColor(false);
}

static void updateLongPress()
{
  if (adKeyState == 5)
  {
    if (!sw5LongPressHandled && millis() - sw5PressMillis >= SW5_STOP_PRESS_MS)
    {
      handleSw5LongPress();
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
    lastLongActionMillis = now;
    longActionStarted = true;
  }
}

void inputInit()
{
  pinMode(ADKEY_OUT_PIN, INPUT);
  analogSetPinAttenuation(ADKEY_OUT_PIN, ADC_11db);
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
      if (!sw5LongPressHandled && sw5StartArmed)
      {
        handleSw5ShortPress();
      }
      else if (!sw5LongPressHandled)
      {
        Serial.println("SW5 release ignored (press did not follow 300 ms idle)");
      }
      sw5PressMillis = 0;
      sw5LongPressHandled = false;
      sw5StartArmed = false;
    }

    bool editsBlocked = programIsRunning();
    if (editsBlocked && adKeyState >= 1 && adKeyState <= 4)
    {
      // Decision 58: the program owns the target; SW1-SW4 do nothing while it runs.
      Serial.println("Buttons: ignored (program running)");
    }
    else if (adKeyState == 1)
    {
      moveSelection(-1);
    }
    else if (adKeyState == 4)
    {
      moveSelection(1);
    }
    else if (adKeyState == 2 || adKeyState == 3)
    {
      handleActionButton(adKeyState);
    }
    else if (adKeyState == 5)
    {
      sw5PressMillis = now;
      sw5LongPressHandled = false;
      sw5StartArmed = (previousState == 0) && (now - debouncedIdleStartMillis >= SW5_START_IDLE_MS);
    }
    else if (adKeyState == 0)
    {
      debouncedIdleStartMillis = now;
      longActionStarted = false;
    }
  }

  updateLongPress();
}
