// Safety layer and the ONLY relay driver. Owner: control-logic.
// No other module writes RELAY_HEATER_PIN or RELAY_COOLER_PIN.
// ONE controlled relay (RELAY_HEATER_PIN, CH2) drives the heater OR the cooler, whichever is plugged
// in; the HOT/COLD mode says which (decisions 62, 64, 65). The unused relay (RELAY_COOLER_PIN, CH1)
// is never driven active.
#include <Arduino.h>
#include <math.h>
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_task_wdt.h"
#include "pins.h"
#include "safety.h"
#include "sensors.h"
#include "thermostat.h"
#include "timer.h"
#include "program.h"
#include "config_store.h"
#include "cooking.h"
#include "input.h"

// The watchdog timeout is the core's TWDT configuration (core 3.3.11 sdkconfig); the sketch does
// not change it. These checks stop the build if the core's configuration ever differs.
#if !defined(CONFIG_ESP_TASK_WDT_INIT) || !defined(CONFIG_ESP_TASK_WDT_PANIC)
#error "Task watchdog must be initialized at startup and panic (reboot) on timeout"
#endif
static_assert((unsigned)CONFIG_ESP_TASK_WDT_TIMEOUT_S == SAFETY_WATCHDOG_TIMEOUT_S,
              "Core task watchdog timeout differs from SAFETY_WATCHDOG_TIMEOUT_S");
static_assert(SAFETY_OVERTEMP_RELEASE_C > 0.0f, "Lockout release margin must be positive");
static_assert(SAFETY_UNDERTEMP_RELEASE_C > 0.0f, "Lockout release margin must be positive");
static_assert(SAFETY_HARD_MIN_C + SAFETY_UNDERTEMP_RELEASE_C < SAFETY_HARD_MAX_C - SAFETY_OVERTEMP_RELEASE_C,
              "Hard minimum and maximum release bands overlap");
static_assert(SAFETY_WRONG_DIR_C > 0.0f, "Wrong-direction threshold must be positive");
static_assert(TEMP_SENSOR_COUNT == 2, "Status bits 0/1 describe exactly two sensors");

// The controlled relay (RELAY_HEATER_PIN, CH2) drives the appliance of the current mode (decisions 62, 65).
static bool relayOn = false;
static bool relayIsHot = true;                  // mode in which the relay was last switched ON
static unsigned long lastRelaySwitchMillis = 0; // last ON or OFF switch (either mode); boot counts as an OFF
static float averageAtOn = NAN;                 // sensor average when the relay last switched ON
static bool overTempLockout = false;
static bool underTempLockout = false;
static bool wrongDirectionFault = false;
static bool watchdogArmed = false;
static bool watchdogArmAttempted = false;
static uint16_t lastPrintedStatus = 0xFFFF;     // forces one status line on the first update
static bool estopLatched = false;               // software E-stop latch (decision 69); RAM only, loop task only

// Writes the controlled relay pin (RELAY_HEATER_PIN, CH2). In dry-run mode the pin is always driven inactive.
static void writeRelayPin(bool on)
{
  bool drive = on && !SAFETY_DRY_RUN;
  digitalWrite(RELAY_HEATER_PIN, drive ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
}

// The ONLY write to the unused relay (RELAY_COOLER_PIN, CH1, decisions 62, 65) anywhere: always the
// inactive level.
static void writeCoolerPinInactive()
{
  digitalWrite(RELAY_COOLER_PIN, RELAY_INACTIVE_LEVEL);
}

static void initRelayPin(uint8_t pin)
{
  // Core 3.3.11 digitalWrite() does nothing before pinMode() (esp32-hal-gpio.c __digitalWrite:
  // it writes only if the pin is already registered as GPIO by pinMode(), otherwise it only logs).
  // So the output level is preset with the IDF call the core itself uses (gpio_set_level, declared in
  // driver/gpio.h shipped with core 3.3.11) before pinMode() enables the output driver.
  // ASSUMPTION: the preset level survives gpio_config() inside pinMode() (IDF source not in this
  // install; not verified). With RELAY_ACTIVE_LEVEL HIGH it does not matter: inactive = LOW.
  gpio_set_level((gpio_num_t)pin, RELAY_INACTIVE_LEVEL);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, RELAY_INACTIVE_LEVEL);
}

void safetyInit()
{
  initRelayPin(RELAY_HEATER_PIN);
  initRelayPin(RELAY_COOLER_PIN);
  writeRelayPin(false);
  writeCoolerPinInactive();
  relayOn = false;
  relayIsHot = true;
  averageAtOn = NAN;
  overTempLockout = false;
  underTempLockout = false;
  wrongDirectionFault = false;
  lastRelaySwitchMillis = millis(); // the minimum OFF time counts from boot
}

void safetyEnableWatchdog()
{
  watchdogArmAttempted = true;
  enableLoopWDT();
  // esp_task_wdt_status(NULL) queries the calling task (setup() runs in the loop task):
  // ESP_OK = subscribed.
  watchdogArmed = (esp_task_wdt_status(NULL) == ESP_OK);
  if (watchdogArmed)
  {
    Serial.printf("Watchdog armed: loop task, %u s, panic => reboot\n", SAFETY_WATCHDOG_TIMEOUT_S);
  }
  else
  {
    Serial.println("SAFETY FAULT: watchdog NOT armed; relay locked OFF until reboot");
  }
}

static const char *requestName(ThermostatRequest request)
{
  switch (request)
  {
    case THERMOSTAT_HEAT_ON:
      return "HEAT_ON";
    case THERMOSTAT_COOL_ON:
      return "COOL_ON";
    case THERMOSTAT_OFF:
      return "OFF";
    default:
      return "OFF_NOW";
  }
}

// Switches the relay. isHot = the mode the switch belongs to (recorded only on ON).
static void setRelay(bool on, bool isHot, const char *reason)
{
  if (on)
  {
    relayIsHot = isHot;
    averageAtOn = sensorsGetCurrentTemp();
  }
  relayOn = on;
  lastRelaySwitchMillis = millis();
  writeRelayPin(on);
  Serial.printf("RELAY %s %s%s (%s) avg=%.2f hottest=%.2f coldest=%.2f\n",
                on ? "ON" : "OFF",
                relayIsHot ? "HEAT" : "COOL",
                SAFETY_DRY_RUN ? " (dry-run, pin stays inactive)" : "",
                reason,
                sensorsGetCurrentTemp(),
                sensorsGetHottestTemp(),
                sensorsGetColdestTemp());
}

// Lockouts and the wrong-direction fault (latches and their release rules, decisions 44, 63, 64).
static void updateLatches(unsigned long now, bool cooking)
{
  float hottest = sensorsGetHottestTemp();
  float coldest = sensorsGetColdestTemp();

  // Over-temperature lockout: latches at the hard max (both modes); clears only when cooking is
  // stopped and the hottest valid sensor is below max - release.
  if (!isnan(hottest) && hottest >= SAFETY_HARD_MAX_C)
  {
    if (!overTempLockout)
    {
      Serial.printf("SAFETY: over-temperature lockout (hottest=%.2f >= %.1f)\n", hottest, SAFETY_HARD_MAX_C);
    }
    overTempLockout = true;
  }
  else if (overTempLockout && !cooking && !isnan(hottest) &&
           hottest < SAFETY_HARD_MAX_C - SAFETY_OVERTEMP_RELEASE_C)
  {
    overTempLockout = false;
    Serial.printf("SAFETY: over-temperature lockout cleared (hottest=%.2f)\n", hottest);
  }

  // Under-temperature lockout: latches at the hard min (both modes, decision 64); clears only when
  // cooking is stopped and the coldest valid sensor is above min + release.
  if (!isnan(coldest) && coldest <= SAFETY_HARD_MIN_C)
  {
    if (!underTempLockout)
    {
      Serial.printf("SAFETY: under-temperature lockout (coldest=%.2f <= %.1f)\n", coldest, SAFETY_HARD_MIN_C);
    }
    underTempLockout = true;
  }
  else if (underTempLockout && !cooking && !isnan(coldest) &&
           coldest > SAFETY_HARD_MIN_C + SAFETY_UNDERTEMP_RELEASE_C)
  {
    underTempLockout = false;
    Serial.printf("SAFETY: under-temperature lockout cleared (coldest=%.2f)\n", coldest);
  }

  // Wrong-direction fault: cleared when cooking is not active (STOP, decision 64).
  if (wrongDirectionFault && !cooking)
  {
    wrongDirectionFault = false;
    Serial.println("SAFETY: wrong-direction fault cleared (cooking stopped)");
  }

  // Detection (decision 63): relay ON continuously for SAFETY_WRONG_DIR_MS, and the average moved
  // SAFETY_WRONG_DIR_C or more the wrong way since switch-ON. lastRelaySwitchMillis is the switch-ON
  // time while the relay is ON. A NaN average means a sensor fault, which switches OFF anyway.
  if (relayOn && !wrongDirectionFault && now - lastRelaySwitchMillis >= SAFETY_WRONG_DIR_MS)
  {
    float average = sensorsGetCurrentTemp();
    if (!isnan(average) && !isnan(averageAtOn))
    {
      float rise = average - averageAtOn;
      bool wrong = relayIsHot ? (-rise >= SAFETY_WRONG_DIR_C) : (rise >= SAFETY_WRONG_DIR_C);
      if (wrong)
      {
        wrongDirectionFault = true;
        Serial.printf("SAFETY: wrong-direction fault (%s, avg at ON=%.2f, now=%.2f)\n",
                      relayIsHot ? "HEAT but falling" : "COOL but rising", averageAtOn, average);
      }
    }
  }
}

static void estopTakeAndHandle(); // software E-stop, defined below

void safetyUpdate()
{
  unsigned long now = millis();
  bool cooking = timerIsCookingActive();
  bool isHot = configGetIsHot();

  updateLatches(now, cooking);

  float hottest = sensorsGetHottestTemp();
  float coldest = sensorsGetColdestTemp();
  ThermostatRequest request = thermostatGetRequest();

  // A press after safetyEstopUpdate() in this pass is taken here, right before the relay decision
  // (qa-safety finding 3): the relay is forced OFF and estopLatched is set, so `fault` below is true
  // and the relay cannot switch ON in this pass. cookingStop() here leaves a consistent state: the
  // program and cooking flags are cleared together; `cooking` above is only used by updateLatches()
  // (already run; its STOP-dependent releases happen in the next pass); the status bits, the buzzer
  // and displayUiRedrawIfNeeded() read the cooking state fresh after this call.
  estopTakeAndHandle();

  // Independent clamp: never ON at/above the hard max, at/below the hard min, or without a reading,
  // whatever the target and the mode.
  bool hardLimitBlocks = isnan(hottest) || hottest >= SAFETY_HARD_MAX_C ||
                         isnan(coldest) || coldest <= SAFETY_HARD_MIN_C;
  bool fault = !sensorsOk() || overTempLockout || underTempLockout || wrongDirectionFault ||
               hardLimitBlocks || (watchdogArmAttempted && !watchdogArmed) || estopLatched;

  // Interlock (decision 62): an ON request counts only if it matches the current mode.
  bool requestOnForMode = (request == THERMOSTAT_HEAT_ON && isHot) ||
                          (request == THERMOSTAT_COOL_ON && !isHot);
  bool requestOnWrongMode = (request == THERMOSTAT_HEAT_ON && !isHot) ||
                            (request == THERMOSTAT_COOL_ON && isHot);
  // Mode changed while ON (decision 64): immediate OFF.
  bool modeMismatch = relayOn && relayIsHot != isHot;

  if (relayOn)
  {
    if (fault)
    {
      setRelay(false, isHot, "fault/limit");
    }
    else if (modeMismatch || requestOnWrongMode)
    {
      setRelay(false, isHot, "mode changed/interlock");
    }
    else if (request == THERMOSTAT_OFF_NOW)
    {
      setRelay(false, isHot, "stop/timer/setting");
    }
    else if (request == THERMOSTAT_OFF && now - lastRelaySwitchMillis >= SAFETY_MIN_ON_MS)
    {
      setRelay(false, isHot, "target reached");
    }
    // else: stays ON (matching ON request, or a normal OFF waiting for SAFETY_MIN_ON_MS).
  }
  else if (!fault && requestOnForMode && !isnan(sensorsGetCurrentTemp()))
  {
    unsigned long minOffMs = isHot ? SAFETY_MIN_OFF_MS : SAFETY_MIN_OFF_COOL_MS;
    if (now - lastRelaySwitchMillis >= minOffMs)
    {
      setRelay(true, isHot, isHot ? "below target - heat hysteresis" : "above target + cool hysteresis");
    }
  }

  // Re-assert both pins every pass (cheap register writes) so a disturbed pin is corrected.
  writeRelayPin(relayOn);
  writeCoolerPinInactive();

  uint16_t status = safetyGetStatusBits();
  if (status != lastPrintedStatus)
  {
    lastPrintedStatus = status;
    Serial.printf("STATUS 0x%04X: s1Fault=%d s2Fault=%d diffWarn=%d stale=%d overTemp=%d underTemp=%d "
                  "wrongDir=%d heat=%d cool=%d mode=%s running=%d timerFinished=%d progRunning=%d "
                  "progFinished=%d request=%s\n",
                  status,
                  (status & SAFETY_STATUS_SENSOR1_FAULT) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSOR2_FAULT) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSORS_DISAGREE) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSOR_STALE) ? 1 : 0,
                  (status & SAFETY_STATUS_OVERTEMP_LOCKOUT) ? 1 : 0,
                  (status & SAFETY_STATUS_UNDERTEMP_LOCKOUT) ? 1 : 0,
                  (status & SAFETY_STATUS_WRONG_DIRECTION) ? 1 : 0,
                  (status & SAFETY_STATUS_HEATER_ON) ? 1 : 0,
                  (status & SAFETY_STATUS_COOLER_ON) ? 1 : 0,
                  isHot ? "HEAT" : "COOL",
                  (status & SAFETY_STATUS_RUNNING) ? 1 : 0,
                  (status & SAFETY_STATUS_TIMER_FINISHED) ? 1 : 0,
                  (status & SAFETY_STATUS_PROGRAM_RUNNING) ? 1 : 0,
                  (status & SAFETY_STATUS_PROGRAM_FINISHED) ? 1 : 0,
                  requestName(request));
  }
}

// ---- Software emergency stop (decisions 69, 72). NOT a certified emergency stop.

// Drives the controlled relay pin inactive and re-asserts the unused relay inactive (pins.h level
// constants only, human condition of decision 72), then does setRelay()'s OFF bookkeeping. The
// minimum-OFF time restarts only if the relay was ON. Returns true if the relay was ON.
static bool estopForceRelayOff()
{
  digitalWrite(RELAY_HEATER_PIN, RELAY_INACTIVE_LEVEL);
  writeCoolerPinInactive();
  bool wasOn = relayOn;
  if (wasOn)
  {
    relayOn = false;
    lastRelaySwitchMillis = millis();
  }
  return wasOn;
}

// Takes a pending E-stop request (input.h) and handles it: relay OFF, measurement, latch,
// cookingStop(), "ESTOP response" print. The ONE routine for safetyEstopUpdate() and safetyUpdate(),
// so the print and the measurement are identical from both call sites. No request => no effect.
static void estopTakeAndHandle()
{
  uint32_t isrMicros = 0;
  if (!inputTakeEstopRequest(&isrMicros))
  {
    return;
  }

  // Relay OFF first; the stamp is taken right after the pin write.
  digitalWrite(RELAY_HEATER_PIN, RELAY_INACTIVE_LEVEL);
  uint32_t offMicros = (uint32_t)micros();
  bool wasOn = estopForceRelayOff();

  bool repeat = estopLatched;
  estopLatched = true;
  cookingStop();

  uint32_t responseUs = offMicros - isrMicros; // unsigned subtraction: correct across the micros() wrap
  Serial.printf("ESTOP response: %lu us%s (relay was %s%s)\n",
                (unsigned long)responseUs,
                repeat ? " (repeat, already latched)" : "",
                wasOn ? "ON" : "OFF",
                SAFETY_DRY_RUN ? ", dry-run" : "");
}

void safetyEstopUpdate()
{
  estopTakeAndHandle();
}

bool safetyIsEstopLatched()
{
  return estopLatched;
}

void safetyEstopRelease()
{
  if (!estopLatched)
  {
    return;
  }
  estopLatched = false;
  estopForceRelayOff(); // the relay is already OFF while latched; asserted again
  // IDLE: nothing could start while latched (cooking.* refuses START), so cooking is already
  // stopped. Defensive stop only if something is still active (normally never: one line printed).
  if (cookingIsActive())
  {
    cookingStop();
  }
  Serial.println("ESTOP released: IDLE, relay OFF (START needed to cook)");
}

bool safetyIsRelayOn()
{
  return relayOn;
}

bool safetyIsHeaterOn()
{
  return relayOn && relayIsHot;
}

bool safetyIsCoolerOn()
{
  return relayOn && !relayIsHot;
}

bool safetyIsOverTempLockout()
{
  return overTempLockout;
}

bool safetyIsUnderTempLockout()
{
  return underTempLockout;
}

bool safetyIsWrongDirectionFault()
{
  return wrongDirectionFault;
}

uint16_t safetyGetStatusBits()
{
  uint16_t bits = 0;
  if (sensorsIsSensorFault(0))
  {
    bits |= SAFETY_STATUS_SENSOR1_FAULT;
  }
  if (sensorsIsSensorFault(1))
  {
    bits |= SAFETY_STATUS_SENSOR2_FAULT;
  }
  if (sensorsIsDisagree())
  {
    bits |= SAFETY_STATUS_SENSORS_DISAGREE;
  }
  if (overTempLockout)
  {
    bits |= SAFETY_STATUS_OVERTEMP_LOCKOUT;
  }
  if (safetyIsHeaterOn())
  {
    bits |= SAFETY_STATUS_HEATER_ON;
  }
  if (safetyIsCoolerOn())
  {
    bits |= SAFETY_STATUS_COOLER_ON;
  }
  if (timerIsCookingActive())
  {
    bits |= SAFETY_STATUS_RUNNING;
  }
  if (timerIsFinished())
  {
    bits |= SAFETY_STATUS_TIMER_FINISHED;
  }
  if (sensorsIsStale())
  {
    bits |= SAFETY_STATUS_SENSOR_STALE;
  }
  if (programIsRunning())
  {
    bits |= SAFETY_STATUS_PROGRAM_RUNNING;
  }
  if (programIsFinished())
  {
    bits |= SAFETY_STATUS_PROGRAM_FINISHED;
  }
  if (wrongDirectionFault)
  {
    bits |= SAFETY_STATUS_WRONG_DIRECTION;
  }
  if (underTempLockout)
  {
    bits |= SAFETY_STATUS_UNDERTEMP_LOCKOUT;
  }
  return bits;
}
