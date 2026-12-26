// display_ui.cpp — display module (owner: display-ui).
// Stage 0: code moved from cooking_temperature_control.ino (decision 15).
// Stage 4 (decision 58): status (heater, faults, BLE, timer/program finished), program view,
// long durations as h:mm:ss, rounded temperatures, rate-limited rendering without String.
// Decisions 62-64 (cooling mode): HEAT/COOL labels, "<MODE> ON/OFF" output line, TOO COLD and
// WRONG DIR faults; negative temperatures use the same rounding and width fallback.
// Decision 66: no selection blink while cooking except for SELECTION_BLINK_COOKING_MS after a
// navigation/edit press; "AT TARGET OFF" status when the relay went OFF at the target; "--:--"
// for a cooking run without a countdown ("no timer", START at 00:00).
// Decision 67: a difference between the sensors is not a screen fault (no "DISAGREE"); it is a
// BLE-only warning. OVERHEAT (hottest sensor above the hard maximum) is shown as before.
// This module never switches a relay and never writes a setting.
#include <SPI.h>
#include <TFT_eSPI.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pins.h"
#include "display_ui.h"
#include "timer.h"
#include "config_store.h"
#include "sensors.h"
#include "safety.h"
#include "program.h"
#include "ble_service.h"
#include "thermostat.h"

// 1. Screen dimensions
static const int SCREEN_WIDTH = 320;
static const int SCREEN_HEIGHT = 170;
static const int COL_WIDTH = SCREEN_WIDTH / 3;
static const int HEADER_HEIGHT = SCREEN_HEIGHT / 4;
static const int CONTENT_START_X = 1;
static const int CONTENT_START_Y = HEADER_HEIGHT + 1;
static const int SPR_WIDTH = COL_WIDTH - 2;
static const int SPR_HEIGHT = SCREEN_HEIGHT - CONTENT_START_Y;

// Text rows inside the sprites (MC_DATUM y). Font 2 = 16 px, font 4 = 26 px, font 6 = 48 px high.
static const int ROW_TOP_LABEL_Y = 12;   // font 2, program view only ("STEP")
static const int ROW_LINE1_Y = 35;       // font 4: timer ON / program step x/N (unchanged)
static const int ROW_TARGET_Y = 38;      // font 6: target value (unchanged)
static const int ROW_LINE2_Y = 85;       // font 4: time (unchanged)
static const int ROW_MODE_Y = 88;        // font 4: HEAT/COOL (position unchanged)
static const int ROW_BOTTOM_Y = 114;     // font 2: timer/program status, heater state
static const int ROW_FAULT_Y = 100;      // font 2: fault text (current column)
static const int ROW_BLE_Y = 118;        // font 2: BLE status (current column)
// Widest text allowed in a sprite (2 px margin on each side).
static const int TEXT_MAX_WIDTH = SPR_WIDTH - 4;

// Rendering (E11): at most every RENDER_INTERVAL_MS, plus immediately after a selection change,
// a blink toggle, a cooking colour change or a static redraw.
static const unsigned long RENDER_INTERVAL_MS = 200;
// With more than one active fault, the fault line shows each one for this long.
static const unsigned long FAULT_CYCLE_MS = 1500;
// Longest duration shown (99:59:59), equals CONFIG_TIMER_DURATION_MAX_S.
static const uint32_t DISPLAY_DURATION_MAX_S = 359999UL;

// 2. Objects (the only TFT_eSPI instance in the sketch)
static TFT_eSPI tft = TFT_eSPI();
static TFT_eSprite sprTimer = TFT_eSprite(&tft);
static TFT_eSprite sprTarget = TFT_eSprite(&tft);
static TFT_eSprite sprCurrent = TFT_eSprite(&tft);

// 3. Display state
static uint16_t uiBackgroundColor = TFT_BLACK;
static bool uiNeedsRedraw = false;
// Cooking state last applied to uiBackgroundColor (boot: stopped, black background).
static bool appliedCookingActive = false;
// Program state shown in the static header ("Program" instead of "Timer").
static bool appliedProgramRunning = false;
static SelectionField selectedField = TIMER_POWER;
static bool selectedFieldVisible = true;
static unsigned long lastBlinkMillis = 0;
static const unsigned long SELECTION_BLINK_MS = 400;
// Decision 66 (option A): while cooking the selection blinks only this long after the last
// navigation/edit press (displayUiNoteUserActivity()); otherwise the selected field stays visible.
static const unsigned long SELECTION_BLINK_COOKING_MS = 5000;
static unsigned long userActivityMillis = 0;
static bool userActivityWindowOpen = false;
// Cooking state seen by the last displayUiUpdateBlink(); a START closes the blink window at once.
static bool blinkCookingSeen = false;
static bool renderRequested = true;
static unsigned long lastRenderMillis = 0;
// BLE pairing passkey overlay (decision 52). While shown, it covers the whole screen and the
// normal layout is not drawn; it is drawn only when it appears or the passkey changes. Its compact
// fault line is redrawn only when the shown fault text changes (qa Stage 3 note 4).
static bool passkeyOverlayShown = false;
static uint32_t passkeyShown = 0;
static const char* overlayFaultShown = nullptr;

// 4. Formatting helpers (no String, no heap)

// Duration as mm:ss below 100 min (as before), h:mm:ss from 100 min (E5 display part).
static void formatDuration(uint32_t s, char* buf, size_t n)
{
  if (s > DISPLAY_DURATION_MAX_S)
  {
    s = DISPLAY_DURATION_MAX_S;
  }
  if (s < 6000UL)
  {
    snprintf(buf, n, "%02lu:%02lu", (unsigned long)(s / 60UL), (unsigned long)(s % 60UL));
  }
  else
  {
    snprintf(buf, n, "%lu:%02lu:%02lu", (unsigned long)(s / 3600UL),
             (unsigned long)((s / 60UL) % 60UL), (unsigned long)(s % 60UL));
  }
}

// Temperature for font 6 (digits, '.', '-' only). Rounded, never truncated (E8).
// With decimal = true: one decimal if it fits the sprite width, else whole degrees.
static void formatTemp(TFT_eSprite& spr, float t, bool decimal, char* buf, size_t n)
{
  long deci = lroundf(t * 10.0f);
  long absDeci = deci < 0 ? -deci : deci;

  if (decimal)
  {
    snprintf(buf, n, "%s%ld.%ld", (deci < 0) ? "-" : "", absDeci / 10L, absDeci % 10L);
    if (spr.textWidth(buf, 6) <= TEXT_MAX_WIDTH)
    {
      return;
    }
  }

  long whole = lroundf(fabsf(t)); // N2: round the original value, not the rounded tenths
  snprintf(buf, n, "%s%ld", (deci < 0 && whole != 0) ? "-" : "", whole);
}

// Most faults that can be active at once (STOP, OVERHEAT, TOO COLD, WRONG DIR, S1/S2, NO READING).
static const uint8_t MAX_FAULTS = 6;

// Active faults from the safety status bits, in priority order (decision 64:
// OVERHEAT > TOO COLD > WRONG DIR > S1/S2 FAULT > NO READING). Returns the count.
// Decision 67: the sensor-difference bit (status bit 2) is a BLE-only warning and is not listed.
// Decision 72: a latched software STOP (safetyIsEstopLatched(), no status bit) is listed FIRST as
// "STOP"; other faults keep rotating with it. Side effects (accepted): it suppresses
// "AT TARGET OFF" and shows "ERR: STOP" on the pairing overlay.
static uint8_t collectFaults(uint16_t bits, const char* out[], uint8_t maxOut)
{
  uint8_t count = 0;
  const char* list[MAX_FAULTS];

  if (safetyIsEstopLatched())
  {
    list[count++] = "STOP";
  }

  if (bits & SAFETY_STATUS_OVERTEMP_LOCKOUT)
  {
    list[count++] = "OVERHEAT";
  }
  if (bits & SAFETY_STATUS_UNDERTEMP_LOCKOUT)
  {
    list[count++] = "TOO COLD";
  }
  if (bits & SAFETY_STATUS_WRONG_DIRECTION)
  {
    list[count++] = "WRONG DIR";
  }
  bool s1 = (bits & SAFETY_STATUS_SENSOR1_FAULT) != 0;
  bool s2 = (bits & SAFETY_STATUS_SENSOR2_FAULT) != 0;
  if (s1 && s2)
  {
    list[count++] = "S1+S2 FAULT";
  }
  else if (s1)
  {
    list[count++] = "S1 FAULT";
  }
  else if (s2)
  {
    list[count++] = "S2 FAULT";
  }
  if (bits & SAFETY_STATUS_SENSOR_STALE)
  {
    list[count++] = "NO READING";
  }

  uint8_t copied = 0;
  for (; copied < count && copied < maxOut; copied++)
  {
    out[copied] = list[copied];
  }
  return copied;
}

// True when the selected field must be hidden in this blink phase. No blinking while a program
// runs: button edits are ignored then (decision 58).
static bool isBlinkHidden(SelectionField field, bool programRunning)
{
  return !programRunning && selectedField == field && !selectedFieldVisible;
}

// 5. Render functions
static void renderTimer(bool programRunning)
{
  char buf[16];

  sprTimer.fillSprite(uiBackgroundColor);
  sprTimer.setTextDatum(MC_DATUM);

  if (programRunning)
  {
    // Program view: step x/N, step remaining, holding / heating to the step target.
    sprTimer.setTextColor(TFT_CYAN, uiBackgroundColor);
    sprTimer.drawString("STEP", COL_WIDTH / 2, ROW_TOP_LABEL_Y, 2);

    snprintf(buf, sizeof(buf), "%u/%u", (unsigned)(programGetStepIndex() + 1U),
             (unsigned)programGetStepCount());
    sprTimer.drawString(buf, COL_WIDTH / 2, ROW_LINE1_Y, 4);

    formatDuration(programGetStepRemainingS(), buf, sizeof(buf));
    sprTimer.setTextColor(TFT_WHITE, uiBackgroundColor);
    sprTimer.drawString(buf, COL_WIDTH / 2, ROW_LINE2_Y, 4);

    if (programIsHolding())
    {
      sprTimer.setTextColor(TFT_GREEN, uiBackgroundColor);
      sprTimer.drawString("HOLDING", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
    }
    else
    {
      sprTimer.setTextColor(TFT_ORANGE, uiBackgroundColor);
      sprTimer.drawString("TO TARGET", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
    }
  }
  else
  {
    bool isOn = timerIsEnabled();

    if (isOn && !isBlinkHidden(TIMER_POWER, false))
    {
      sprTimer.setTextColor(TFT_GREEN, uiBackgroundColor);
      sprTimer.drawString("ON", COL_WIDTH / 2, ROW_LINE1_Y, 4);
    }
    else if (!isOn && !isBlinkHidden(TIMER_POWER, false))
    {
      sprTimer.setTextColor(TFT_RED, uiBackgroundColor);
      sprTimer.drawString("OFF", COL_WIDTH / 2, SPR_HEIGHT / 2, 4);
    }

    if (isOn && !isBlinkHidden(TIMER_VALUE, false))
    {
      // Decision 66: a cooking run without a countdown (START with the timer at 00:00) shows
      // "--:--" so it does not look like counting. Stopped: the editable value as before.
      if (timerIsCookingActive() && !timerIsCountdownArmed())
      {
        sprTimer.setTextColor(TFT_LIGHTGREY, uiBackgroundColor);
        sprTimer.drawString("--:--", COL_WIDTH / 2, ROW_LINE2_Y, 4);
      }
      else
      {
        formatDuration((uint32_t)timerGetRemainingSeconds(), buf, sizeof(buf));
        sprTimer.setTextColor(TFT_WHITE, uiBackgroundColor);
        sprTimer.drawString(buf, COL_WIDTH / 2, ROW_LINE2_Y, 4);
      }
    }

    if (timerIsFinished())
    {
      sprTimer.setTextColor(TFT_YELLOW, uiBackgroundColor);
      sprTimer.drawString("DONE", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
    }
    else if (programIsFinished())
    {
      sprTimer.setTextColor(TFT_YELLOW, uiBackgroundColor);
      sprTimer.drawString("PROG DONE", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
    }
  }

  sprTimer.pushSprite(CONTENT_START_X, CONTENT_START_Y);
}

static void renderTargetTemp(bool programRunning, uint16_t statusBits)
{
  char buf[16];

  sprTarget.fillSprite(uiBackgroundColor);
  sprTarget.setTextDatum(MC_DATUM);

  // While a program runs the step target is the target (decision 58).
  float temp = programRunning ? programGetTargetC() : configGetTargetTemp();
  if (isnan(temp))
  {
    temp = configGetTargetTemp();
  }
  bool hot = configGetIsHot();

  if (!isBlinkHidden(TARGET_VALUE, programRunning))
  {
    // Whole degrees as before; one decimal only for a fractional target (0.1 C steps over BLE).
    long deci = lroundf(temp * 10.0f);
    formatTemp(sprTarget, temp, (deci % 10L) != 0, buf, sizeof(buf));
    sprTarget.setTextColor(programRunning ? TFT_CYAN : TFT_WHITE, uiBackgroundColor);
    sprTarget.drawString(buf, COL_WIDTH / 2, ROW_TARGET_Y, 6);
  }

  if (!isBlinkHidden(TARGET_MODE, programRunning))
  {
    // Decision 64: mode labels HEAT/COOL (were HOT/COLD); same colours and position.
    sprTarget.setTextColor(hot ? TFT_RED : TFT_CYAN, uiBackgroundColor);
    sprTarget.drawString(hot ? "HEAT" : "COOL", COL_WIDTH / 2, ROW_MODE_Y, 4);
  }

  // Decision 62/64: one relay; bit 4 = relay ON in HEAT, bit 5 = relay ON in COOL. The line shows
  // the selected mode with the output state.
  bool outputOn = (statusBits & (SAFETY_STATUS_HEATER_ON | SAFETY_STATUS_COOLER_ON)) != 0;
  // Decision 66: faults keep priority over the "target reached, power off" message.
  const char* anyFault[1];
  bool faultActive = collectFaults(statusBits, anyFault, 1) > 0;
  if (outputOn)
  {
    sprTarget.setTextColor(hot ? TFT_ORANGE : TFT_CYAN, uiBackgroundColor);
    sprTarget.drawString(hot ? "HEAT ON" : "COOL ON", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
  }
  else if (!faultActive && thermostatIsTargetReached())
  {
    const char* msg = "AT TARGET OFF";
    if (sprTarget.textWidth(msg, 2) > TEXT_MAX_WIDTH)
    {
      msg = "AT TARGET";
    }
    sprTarget.setTextColor(TFT_GREEN, uiBackgroundColor);
    sprTarget.drawString(msg, COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
  }
  else
  {
    sprTarget.setTextColor(TFT_LIGHTGREY, uiBackgroundColor);
    sprTarget.drawString(hot ? "HEAT OFF" : "COOL OFF", COL_WIDTH / 2, ROW_BOTTOM_Y, 2);
  }

  sprTarget.pushSprite(COL_WIDTH + CONTENT_START_X, CONTENT_START_Y);
}

static void renderCurrentTemp(uint16_t statusBits, unsigned long now)
{
  char buf[16];
  float temp = sensorsGetCurrentTemp();

  sprCurrent.fillSprite(uiBackgroundColor);
  sprCurrent.setTextDatum(MC_DATUM);

  if (isnan(temp))
  {
    // Font 6 has no letters, so "ERR" is drawn in font 4.
    sprCurrent.setTextColor(TFT_RED, uiBackgroundColor);
    sprCurrent.drawString("ERR", COL_WIDTH / 2, SPR_HEIGHT / 2, 4);
  }
  else
  {
    formatTemp(sprCurrent, temp, true, buf, sizeof(buf));
    // Red during the over-temperature or the under-temperature (hard min) lockout.
    bool limitLockout =
        (statusBits & (SAFETY_STATUS_OVERTEMP_LOCKOUT | SAFETY_STATUS_UNDERTEMP_LOCKOUT)) != 0;
    sprCurrent.setTextColor(limitLockout ? TFT_RED : TFT_WHITE, uiBackgroundColor);
    sprCurrent.drawString(buf, COL_WIDTH / 2, SPR_HEIGHT / 2, 6);
  }

  const char* faults[MAX_FAULTS];
  uint8_t faultCount = collectFaults(statusBits, faults, MAX_FAULTS);
  if (faultCount > 0)
  {
    sprCurrent.setTextColor(TFT_RED, uiBackgroundColor);
    sprCurrent.drawString(faults[(now / FAULT_CYCLE_MS) % faultCount], COL_WIDTH / 2, ROW_FAULT_Y, 2);
  }

  // BLE status. ASSUMPTION: "not connected" is shown as advertising (no getter tells whether
  // BLE failed to start; ble_service restarts advertising on disconnect, decision 52).
  if (bleServiceIsBonded())
  {
    sprCurrent.setTextColor(TFT_GREEN, uiBackgroundColor);
    sprCurrent.drawString("BLE BONDED", COL_WIDTH / 2, ROW_BLE_Y, 2);
  }
  else if (bleServiceIsConnected())
  {
    sprCurrent.setTextColor(TFT_YELLOW, uiBackgroundColor);
    sprCurrent.drawString("BLE CONN", COL_WIDTH / 2, ROW_BLE_Y, 2);
  }
  else
  {
    sprCurrent.setTextColor(TFT_LIGHTGREY, uiBackgroundColor);
    sprCurrent.drawString("BLE ADV", COL_WIDTH / 2, ROW_BLE_Y, 2);
  }

  sprCurrent.pushSprite((COL_WIDTH * 2) + CONTENT_START_X, CONTENT_START_Y);
}

// 6. Static UI drawing
static void drawStaticUI()
{
  appliedProgramRunning = programIsRunning();

  tft.fillScreen(uiBackgroundColor);
  tft.drawFastHLine(0, HEADER_HEIGHT, SCREEN_WIDTH, TFT_WHITE);
  tft.drawFastVLine(COL_WIDTH, 0, SCREEN_HEIGHT, TFT_WHITE);
  tft.drawFastVLine(COL_WIDTH * 2, 0, SCREEN_HEIGHT, TFT_WHITE);

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, uiBackgroundColor);

  int centerY = HEADER_HEIGHT / 2;
  tft.drawString(appliedProgramRunning ? "Program" : "Timer", COL_WIDTH / 2, centerY, 2);
  tft.drawString("Target Temp", COL_WIDTH + (COL_WIDTH / 2), centerY, 2);
  tft.drawString("Current Temp", (COL_WIDTH * 2) + (COL_WIDTH / 2), centerY, 2);

  renderRequested = true; // the columns are drawn over the new grid in the same pass
}

// Passkey overlay rows.
static const int OVERLAY_TITLE_Y = 28;
static const int OVERLAY_DIGITS_Y = SCREEN_HEIGHT / 2 + 4;
static const int OVERLAY_HINT_Y = 128;
static const int OVERLAY_FAULT_Y = 152;

// Compact fault text for the overlay: the highest-priority fault, "TEMP ERR" when there is no
// valid temperature without a fault bit (e.g. before the first read), else nullptr (no fault).
static const char* overlayFaultText()
{
  const char* faults[1];
  if (collectFaults(safetyGetStatusBits(), faults, 1) > 0)
  {
    return faults[0];
  }
  if (isnan(sensorsGetCurrentTemp()))
  {
    return "TEMP ERR";
  }
  return nullptr;
}

static void drawOverlayFaultLine(const char* text)
{
  tft.fillRect(2, OVERLAY_FAULT_Y - 9, SCREEN_WIDTH - 4, 18, TFT_BLACK);
  if (text != nullptr)
  {
    char line[24];
    snprintf(line, sizeof(line), "ERR: %s", text);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString(line, SCREEN_WIDTH / 2, OVERLAY_FAULT_Y, 2);
  }
  overlayFaultShown = text;
}

// Full-screen pairing passkey (decision 52). Never printed to Serial.
static void drawPasskeyOverlay(uint32_t passkey)
{
  char digits[8];
  snprintf(digits, sizeof(digits), "%06lu", (unsigned long)(passkey % 1000000UL));

  tft.fillScreen(TFT_BLACK);
  tft.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, TFT_WHITE);
  tft.setTextDatum(MC_DATUM);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Pairing PIN", SCREEN_WIDTH / 2, OVERLAY_TITLE_Y, 4);

  // Font 6 (digits only, 48 px high), already used for the temperatures.
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString(digits, SCREEN_WIDTH / 2, OVERLAY_DIGITS_Y, 6);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Enter this PIN on the phone", SCREEN_WIDTH / 2, OVERLAY_HINT_Y, 2);

  drawOverlayFaultLine(overlayFaultText());
}

// Returns true while the overlay is shown (the normal layout must not be drawn).
// Draws the overlay only when it appears or the passkey changes, and its fault line only when the
// fault text changes; when it disappears, redraws the static grid so the caller can render the
// three columns over it in the same pass.
static bool updatePasskeyOverlay()
{
  uint32_t passkey = 0;
  bool active = bleServiceGetPairingPasskey(&passkey);

  if (active)
  {
    if (!passkeyOverlayShown || passkey != passkeyShown)
    {
      drawPasskeyOverlay(passkey);
      passkeyOverlayShown = true;
      passkeyShown = passkey;
    }
    else
    {
      const char* fault = overlayFaultText();
      bool changed = (fault == nullptr || overlayFaultShown == nullptr)
                         ? (fault != overlayFaultShown)
                         : (strcmp(fault, overlayFaultShown) != 0);
      if (changed)
      {
        drawOverlayFaultLine(fault);
      }
    }
    return true;
  }

  if (passkeyOverlayShown)
  {
    passkeyOverlayShown = false;
    passkeyShown = 0;
    overlayFaultShown = nullptr;
    drawStaticUI();
    uiNeedsRedraw = false;
  }
  return false;
}

// 7. Public functions
void displayUiBacklightOn()
{
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
}

void displayUiInit()
{
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(uiBackgroundColor);

  sprTimer.createSprite(SPR_WIDTH, SPR_HEIGHT);
  sprTarget.createSprite(SPR_WIDTH, SPR_HEIGHT);
  sprCurrent.createSprite(SPR_WIDTH, SPR_HEIGHT);

  drawStaticUI();
}

void displayUiUpdateBlink()
{
  // G4: another writer (BLE, reset to defaults) switched the timer OFF while the hidden
  // TIMER_VALUE field was selected: move the selection to TIMER_POWER (decision 38 rule).
  if (selectedField == TIMER_VALUE && !timerIsEnabled())
  {
    displayUiSelectField(TIMER_POWER);
  }

  unsigned long now = millis();

  // Decision 66 (option A): a START (from any source) closes the blink window at once.
  bool cooking = timerIsCookingActive();
  if (cooking && !blinkCookingSeen)
  {
    userActivityWindowOpen = false;
  }
  blinkCookingSeen = cooking;

  // The window closes after SELECTION_BLINK_COOKING_MS (also avoids a millis() wrap re-opening it).
  if (userActivityWindowOpen && now - userActivityMillis >= SELECTION_BLINK_COOKING_MS)
  {
    userActivityWindowOpen = false;
  }

  if (cooking && !userActivityWindowOpen)
  {
    // No blink while cooking: keep the selected field visible.
    if (!selectedFieldVisible)
    {
      selectedFieldVisible = true;
      renderRequested = true;
    }
    lastBlinkMillis = now;
    return;
  }

  if (now - lastBlinkMillis >= SELECTION_BLINK_MS)
  {
    lastBlinkMillis = now;
    selectedFieldVisible = !selectedFieldVisible;
    renderRequested = true;
  }
}

void displayUiNoteUserActivity()
{
  userActivityMillis = millis();
  userActivityWindowOpen = true;
}

void displayUiRedrawIfNeeded()
{
  // E4: timer.* can stop cooking by itself (timer reached 0). Apply the same colour change as
  // a button STOP/START. When input.cpp already applied it, the states match and nothing extra happens.
  bool cookingActive = timerIsCookingActive();
  if (cookingActive != appliedCookingActive)
  {
    displayUiSetCookingColor(cookingActive);
  }

  // The timer column header shows "Program" while a program runs.
  if (programIsRunning() != appliedProgramRunning)
  {
    uiNeedsRedraw = true;
  }

  // While the pairing overlay is shown the request stays pending; the overlay's removal
  // redraws the static UI (with the current background colour) and clears it.
  if (uiNeedsRedraw && !passkeyOverlayShown)
  {
    drawStaticUI();
    uiNeedsRedraw = false;
  }
}

void displayUiRender()
{
  if (updatePasskeyOverlay())
  {
    return; // the overlay covers the screen; do not draw the columns over it
  }

  unsigned long now = millis();
  if (!renderRequested && now - lastRenderMillis < RENDER_INTERVAL_MS)
  {
    return;
  }
  renderRequested = false;
  lastRenderMillis = now;

  bool programRunning = programIsRunning();
  uint16_t statusBits = safetyGetStatusBits();

  renderTimer(programRunning);
  renderTargetTemp(programRunning, statusBits);
  renderCurrentTemp(statusBits, now);
}

void displayUiSetCookingColor(bool active)
{
  uiBackgroundColor = active ? TFT_DARKGREEN : TFT_BLACK;
  appliedCookingActive = active;
  uiNeedsRedraw = true;
}

SelectionField displayUiGetSelectedField()
{
  return selectedField;
}

void displayUiSelectField(SelectionField field)
{
  selectedField = field;

  selectedFieldVisible = true;
  lastBlinkMillis = millis();
  renderRequested = true;
}
