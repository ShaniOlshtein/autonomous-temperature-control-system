// Safety layer and the ONLY relay driver. Owner: control-logic.
// No other module writes RELAY_HEATER_PIN or RELAY_COOLER_PIN.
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

// The watchdog timeout is the core's TWDT configuration (core 3.3.11 sdkconfig); the sketch does
// not change it. These checks stop the build if the core's configuration ever differs.
#if !defined(CONFIG_ESP_TASK_WDT_INIT) || !defined(CONFIG_ESP_TASK_WDT_PANIC)
#error "Task watchdog must be initialized at startup and panic (reboot) on timeout"
#endif
static_assert((unsigned)CONFIG_ESP_TASK_WDT_TIMEOUT_S == SAFETY_WATCHDOG_TIMEOUT_S,
              "Core task watchdog timeout differs from SAFETY_WATCHDOG_TIMEOUT_S");
static_assert(SAFETY_OVERTEMP_RELEASE_C > 0.0f, "Lockout release margin must be positive");
static_assert(TEMP_SENSOR_COUNT == 2, "Status bits 0/1 describe exactly two sensors");

// No cooler exists (decision 42): this is the cooler's only state and it is never true.
static const bool coolerOn = false;

static bool heaterOn = false;
static unsigned long lastHeaterSwitchMillis = 0; // last ON or OFF switch; boot counts as an OFF
static bool overTempLockout = false;
static bool watchdogArmed = false;
static bool watchdogArmAttempted = false;
static uint16_t lastPrintedStatus = 0xFFFF;      // forces one status line on the first update

// Writes the heater pin. In dry-run mode the pin is always driven inactive.
static void writeHeaterPin(bool on)
{
  bool drive = on && !SAFETY_DRY_RUN;
  digitalWrite(RELAY_HEATER_PIN, drive ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL);
}

// The ONLY write to the cooler pin anywhere: always the inactive level.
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
  writeHeaterPin(false);
  writeCoolerPinInactive();
  heaterOn = false;
  overTempLockout = false;
  lastHeaterSwitchMillis = millis(); // the minimum OFF time counts from boot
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
    Serial.println("SAFETY FAULT: watchdog NOT armed; heater locked OFF until reboot");
  }
}

static const char *requestName(ThermostatRequest request)
{
  switch (request)
  {
    case THERMOSTAT_ON:
      return "ON";
    case THERMOSTAT_OFF:
      return "OFF";
    default:
      return "OFF_NOW";
  }
}

static void setHeater(bool on, const char *reason)
{
  heaterOn = on;
  lastHeaterSwitchMillis = millis();
  writeHeaterPin(on);
  Serial.printf("HEATER %s%s (%s) avg=%.2f hottest=%.2f\n",
                on ? "ON" : "OFF",
                SAFETY_DRY_RUN ? " (dry-run, pin stays inactive)" : "",
                reason,
                sensorsGetCurrentTemp(),
                sensorsGetHottestTemp());
}

void safetyUpdate()
{
  unsigned long now = millis();
  float hottest = sensorsGetHottestTemp();

  // Over-temperature lockout: latches at the hard max; clears only when cooking is stopped and the
  // hottest valid sensor is below max - release.
  if (!isnan(hottest) && hottest >= SAFETY_HARD_MAX_C)
  {
    if (!overTempLockout)
    {
      Serial.printf("SAFETY: over-temperature lockout (hottest=%.2f >= %.1f)\n", hottest, SAFETY_HARD_MAX_C);
    }
    overTempLockout = true;
  }
  else if (overTempLockout && !timerIsCookingActive() && !isnan(hottest) &&
           hottest < SAFETY_HARD_MAX_C - SAFETY_OVERTEMP_RELEASE_C)
  {
    overTempLockout = false;
    Serial.printf("SAFETY: over-temperature lockout cleared (hottest=%.2f)\n", hottest);
  }

  ThermostatRequest request = thermostatGetRequest();

  // Independent clamp: never ON at/above the hard max or without a hottest reading, whatever the target.
  bool hardLimitBlocks = isnan(hottest) || hottest >= SAFETY_HARD_MAX_C;
  bool fault = !sensorsOk() || overTempLockout || hardLimitBlocks ||
               (watchdogArmAttempted && !watchdogArmed);
  bool forceOff = fault || request == THERMOSTAT_OFF_NOW;

  if (heaterOn)
  {
    if (forceOff)
    {
      setHeater(false, fault ? "fault/limit" : "stop/mode/timer");
    }
    else if (request == THERMOSTAT_OFF && now - lastHeaterSwitchMillis >= SAFETY_MIN_ON_MS)
    {
      setHeater(false, "target reached");
    }
    // else: stays ON until SAFETY_MIN_ON_MS has passed (normal hysteresis OFF only).
  }
  else if (!forceOff && request == THERMOSTAT_ON && now - lastHeaterSwitchMillis >= SAFETY_MIN_OFF_MS)
  {
    setHeater(true, "below target - hysteresis");
  }

  // Interlock: heater and cooler never ON together (cooler never exists; kept as an explicit check).
  if (heaterOn && coolerOn)
  {
    setHeater(false, "interlock");
  }

  // Re-assert both pins every pass (cheap register writes) so a disturbed pin is corrected.
  writeHeaterPin(heaterOn);
  writeCoolerPinInactive();

  uint16_t status = safetyGetStatusBits();
  if (status != lastPrintedStatus)
  {
    lastPrintedStatus = status;
    Serial.printf("STATUS 0x%03X: s1Fault=%d s2Fault=%d disagree=%d stale=%d lockout=%d heater=%d "
                  "running=%d timerFinished=%d progRunning=%d progFinished=%d request=%s\n",
                  status,
                  (status & SAFETY_STATUS_SENSOR1_FAULT) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSOR2_FAULT) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSORS_DISAGREE) ? 1 : 0,
                  (status & SAFETY_STATUS_SENSOR_STALE) ? 1 : 0,
                  (status & SAFETY_STATUS_OVERTEMP_LOCKOUT) ? 1 : 0,
                  (status & SAFETY_STATUS_HEATER_ON) ? 1 : 0,
                  (status & SAFETY_STATUS_RUNNING) ? 1 : 0,
                  (status & SAFETY_STATUS_TIMER_FINISHED) ? 1 : 0,
                  (status & SAFETY_STATUS_PROGRAM_RUNNING) ? 1 : 0,
                  (status & SAFETY_STATUS_PROGRAM_FINISHED) ? 1 : 0,
                  requestName(request));
  }
}

bool safetyIsHeaterOn()
{
  return heaterOn;
}

bool safetyIsOverTempLockout()
{
  return overTempLockout;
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
  if (heaterOn)
  {
    bits |= SAFETY_STATUS_HEATER_ON;
  }
  if (coolerOn)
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
  return bits;
}
