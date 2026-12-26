// input.cpp — ADKeyboard input module (owner: display-ui).
// Stage 0: code moved from cooking_temperature_control.ino (decision 15).
// Stage 4 (decisions 49, 58): SW5 START on a short-press release, STOP on a hold (E1); the ADC
// value is printed only when the debounced button changes (E10); while a program runs SW1-SW4
// are ignored (the program owns the target); G4 guard for the hidden timer value.
// Decision 61: external START/STOP button on START_STOP_BUTTON_PIN, same behaviour as SW5.
// Decision 66: every debounced press (SW1-SW5, external button) first calls buzzerSilence(); a press
// that silenced a sounding long alarm is consumed (no navigation, no edit, no START arming), but a
// STOP hold from that same press still fires. Accepted SW1-SW4 presses call displayUiNoteUserActivity().
// Decisions 69, 72: software emergency stop. A FALLING-edge interrupt on ESTOP_BUTTON_PIN only sets a
// request flag and a micros() stamp; control-logic takes it with inputTakeEstopRequest() and latches
// the stop (safety.*). While latched: START is not armed/refused on SW5 and the external button,
// SW1-SW4 only log "ignored (STOP latched)", a running long-press edit stops, and holding SW1 for
// ESTOP_RELEASE_HOLD_MS (press begun while latched) calls safetyEstopRelease(). STOP holds still work.
// This is a SOFTWARE stop, NOT a certified emergency stop (decision 69).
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
#include "safety.h"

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

// Decisions 69, 72: software emergency stop on ESTOP_BUTTON_PIN (FALLING edge = press, active LOW).
static_assert(ESTOP_BUTTON_ACTIVE_LEVEL == LOW, "estopIsr uses FALLING: ESTOP_BUTTON_ACTIVE_LEVEL must be LOW");
// Edges closer than this to the last ACCEPTED edge are contact bounce and are ignored.
static const uint32_t ESTOP_DEBOUNCE_US = 50000UL; // 50 ms
// SW1 hold time that releases a latched STOP (counted only from a press that began while latched).
static const unsigned long ESTOP_RELEASE_HOLD_MS = 3000UL;
// Dedicated spinlock for the ISR <-> loop() hand-off below. The two muxes in ble_service.cpp
// (s_queueMux, s_snapMux) guard unrelated BLE data; reusing one would make the E-stop ISR wait on
// BLE critical sections (and BLE on the ISR) and couple two modules that must stay independent.
static portMUX_TYPE s_estopMux = portMUX_INITIALIZER_UNLOCKED;
// Shared with the ISR: written only inside s_estopMux, so volatile + spinlock.
static volatile bool s_estopRequested = false;     // a press not yet taken by loop()
static volatile uint32_t s_estopIsrMicros = 0;     // micros() of the first edge of that request
static volatile bool s_estopEdgeSeen = false;      // an edge was accepted at least once
static volatile uint32_t s_estopLastEdgeMicros = 0; // micros() of the last accepted edge
// SW1 release-hold state (loop context only).
static bool sw1ReleaseCounting = false;  // current SW1 press began while latched
static bool sw1ReleaseFired = false;     // safetyEstopRelease() already called for this press
static unsigned long sw1ReleasePressMillis = 0;

// ISR: only spinlock, micros(), the 50 ms filter and flag + stamp. No Serial, delay, allocation
// or other calls. micros() is ISR-safe in the ESP32 Arduino core (ARDUINO_ISR_ATTR).
// A request that is still pending keeps its first stamp, so the measured time starts at the
// first press, not at a later bounce or re-press.
static void IRAM_ATTR estopIsr()
{
  portENTER_CRITICAL_ISR(&s_estopMux);
  uint32_t nowUs = (uint32_t)micros();
  if (!s_estopEdgeSeen || (uint32_t)(nowUs - s_estopLastEdgeMicros) >= ESTOP_DEBOUNCE_US)
  {
    s_estopEdgeSeen = true;
    s_estopLastEdgeMicros = nowUs;
    if (!s_estopRequested)
    {
      s_estopRequested = true;
      s_estopIsrMicros = nowUs;
    }
  }
  portEXIT_CRITICAL_ISR(&s_estopMux);
}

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
  // Decision 72: an armed START whose release comes after the STOP latched is refused
  // (cookingStartManual() also returns COOKING_BUSY then; this keeps the log and colour clean).
  if (safetyIsEstopLatched())
  {
    Serial.print(source);
    Serial.println(" START refused (STOP latched)");
    return;
  }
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

  // Decision 72: SW1 held for ESTOP_RELEASE_HOLD_MS (press begun while latched) releases the STOP,
  // once per press. Nothing else happens on that press or its release.
  if (adKeyState == 1)
  {
    if (sw1ReleaseCounting && !sw1ReleaseFired && safetyIsEstopLatched()
        && millis() - sw1ReleasePressMillis >= ESTOP_RELEASE_HOLD_MS)
    {
      sw1ReleaseFired = true;
      Serial.println("SW1 held 3 s: STOP released (relay stays OFF, START needed)");
      safetyEstopRelease();
    }
    return;
  }

  if (adKeyState != 2 && adKeyState != 3)
  {
    return;
  }

  // Decision 72: a latched STOP ends a running long-press edit at once; it does not resume on
  // this press after a release.
  if (safetyIsEstopLatched())
  {
    actionPressAccepted = false;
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
      // Decision 72: never armed while the STOP is latched (the STOP hold below still works).
      if (safetyIsEstopLatched())
      {
        extStartArmed = false;
        Serial.println("Ext button START refused (STOP latched)");
      }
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
  // Decisions 69, 72: E-stop button. ASSUMPTION: wiring per the LilyGO schematic as extracted by
  // the Lead (KEY to GND, R3 100K external pull-up to 3V3, C14 100nF to GND; KEY -> GPIO14). The
  // KEY->GPIO14 link and the active level (HIGH at rest, LOW pressed) are ASSUMED until the human's
  // board check. INPUT_PULLUP is harmless in parallel with the external 100K pull-up.
  pinMode(ESTOP_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ESTOP_BUTTON_PIN), estopIsr, FALLING);
}

bool inputTakeEstopRequest(uint32_t* isrMicros)
{
  // Loop context only. Copy and clear under the same spinlock the ISR uses.
  bool requested;
  uint32_t stamp;
  portENTER_CRITICAL(&s_estopMux);
  requested = s_estopRequested;
  stamp = s_estopIsrMicros;
  s_estopRequested = false;
  portEXIT_CRITICAL(&s_estopMux);

  if (requested && isrMicros != nullptr)
  {
    *isrMicros = stamp;
  }
  return requested;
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

    // Decision 72: end of a SW1 press that was counting toward the STOP release. A dropout of
    // ADKEY_DEBOUNCE_MS or more ends the press too, so the 3 s count restarts on the next press.
    if (previousState == 1 && sw1ReleaseCounting)
    {
      if (!sw1ReleaseFired && safetyIsEstopLatched())
      {
        Serial.println("SW1 released before 3 s: STOP stays latched");
      }
      sw1ReleaseCounting = false;
      sw1ReleaseFired = false;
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
    bool estopLatched = safetyIsEstopLatched();
    if (adKeyState == 5)
    {
      sw5PressMillis = now;
      sw5LongPressHandled = false;
      // Decision 61: also requires the external button idle at press start.
      sw5StartArmed = !silenced && (previousState == 0)
                      && (now - debouncedIdleStartMillis >= SW5_START_IDLE_MS) && !extPressed;
      // Decision 72: never armed while the STOP is latched (the STOP hold still works).
      if (estopLatched)
      {
        sw5StartArmed = false;
        Serial.println("SW5 START refused (STOP latched)");
      }
    }
    else if (estopLatched && adKeyState >= 1 && adKeyState <= 4)
    {
      // Decision 72: SW1-SW4 do nothing else while latched (before the "silenced" branch, so a
      // press that silenced the buzzer still counts toward the SW1 release hold).
      if (adKeyState == 1)
      {
        sw1ReleaseCounting = true;
        sw1ReleaseFired = false;
        sw1ReleasePressMillis = now;
        Serial.println("Buttons: SW1 ignored (STOP latched); hold 3 s to release");
      }
      else
      {
        Serial.println("Buttons: ignored (STOP latched)");
      }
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
