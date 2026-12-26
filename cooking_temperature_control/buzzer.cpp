// Active buzzer alerts (decision 66). Owner: control-logic. See buzzer.h.
// Writes only BUZZER_PIN. Never touches a relay pin, never changes timer/thermostat/safety state.
#include <Arduino.h>
#include "driver/gpio.h"
#include "pins.h"
#include "buzzer.h"
#include "safety.h"
#include "timer.h"
#include "thermostat.h"
#include "program.h"

// ASSUMED (Lead, decision 66 proposal): pattern timings.
static constexpr unsigned long BUZZER_ALARM_ON_MS = 500UL;
static constexpr unsigned long BUZZER_ALARM_PERIOD_MS = 1000UL;   // 500 ms ON + 500 ms OFF
static constexpr unsigned long BUZZER_ALARM_MAX_MS = 120000UL;    // 2 min (decision 66)
static constexpr unsigned long BUZZER_BEEP_ON_MS = 150UL;         // short beep: ON 150, OFF 150, ON 150
static constexpr unsigned long BUZZER_BEEP_TOTAL_MS = 3UL * BUZZER_BEEP_ON_MS;
// ASSUMED (control-logic): the first sensor read is about 750 ms after boot; 3 s is a margin.
static constexpr unsigned long BUZZER_BOOT_GRACE_MS = 3000UL;
// ASSUMED (control-logic): a fault bit re-arms after being clear this long.
static constexpr unsigned long BUZZER_FAULT_REARM_MS = 10000UL;

// Bit 2 (SAFETY_STATUS_SENSORS_DISAGREE) is a warning only and never sounds (decision 67).
static constexpr uint16_t BUZZER_FAULT_MASK =
    SAFETY_STATUS_SENSOR1_FAULT | SAFETY_STATUS_SENSOR2_FAULT |
    SAFETY_STATUS_SENSOR_STALE | SAFETY_STATUS_OVERTEMP_LOCKOUT | SAFETY_STATUS_UNDERTEMP_LOCKOUT |
    SAFETY_STATUS_WRONG_DIRECTION;

enum BuzzerState
{
  BUZZER_IDLE,
  BUZZER_ALARM,
  BUZZER_BEEP
};

static BuzzerState state = BUZZER_IDLE;
static unsigned long patternStartMillis = 0;
static bool outputOn = false;
static unsigned long initMillis = 0;

static uint16_t faultArmed = BUZZER_FAULT_MASK;   // bits that may trigger an alarm
static unsigned long faultClearSince[16] = {};    // when each bit was last seen set (for the re-arm)

static bool prevTimerFinished = false;
static bool prevProgramFinished = false;
static bool prevCooking = false;
static bool prevProgramRunning = false;
static bool prevTargetReached = false;
static bool targetBeepDone = false;

static void writeOutput(bool on)
{
  if (on != outputOn)
  {
    outputOn = on;
    digitalWrite(BUZZER_PIN, on ? BUZZER_ACTIVE_LEVEL : BUZZER_INACTIVE_LEVEL);
  }
}

static void startAlarm(unsigned long now, const char *reason)
{
  state = BUZZER_ALARM;
  patternStartMillis = now;
  Serial.printf("BUZZER: alarm (%s)\n", reason);
}

void buzzerInit()
{
  // Same preset pattern as the relays (safety.cpp initRelayPin): core 3.3.11 digitalWrite() does
  // nothing before pinMode(), so the level is preset with gpio_set_level() first.
  gpio_set_level((gpio_num_t)BUZZER_PIN, BUZZER_INACTIVE_LEVEL);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, BUZZER_INACTIVE_LEVEL);
  outputOn = false;
  state = BUZZER_IDLE;
  initMillis = millis();
}

static void detectFaults(unsigned long now)
{
  uint16_t faults = safetyGetStatusBits() & BUZZER_FAULT_MASK;

  for (uint8_t i = 0; i < 16; i++)
  {
    uint16_t bit = (uint16_t)(1u << i);
    if (!(BUZZER_FAULT_MASK & bit))
    {
      continue;
    }
    if (faults & bit)
    {
      faultClearSince[i] = now;
    }
    else if (!(faultArmed & bit) && now - faultClearSince[i] >= BUZZER_FAULT_REARM_MS)
    {
      faultArmed |= bit; // clear long enough: may alarm again
    }
  }

  // Boot grace: the sensor fault bits are set until the first read.
  if (now - initMillis < BUZZER_BOOT_GRACE_MS)
  {
    return;
  }

  // Decision 68: a fault alarms only while cooking is active (manual START or program running).
  // When not cooking, the armed bits are NOT consumed, so a fault still present at START alarms
  // right after START. The re-arm bookkeeping above runs either way.
  if (!(timerIsCookingActive() || programIsRunning()))
  {
    return;
  }

  uint16_t newFaults = faults & faultArmed;
  if (newFaults)
  {
    faultArmed &= (uint16_t)~newFaults;
    char reason[24];
    snprintf(reason, sizeof(reason), "fault 0x%04X", (unsigned)newFaults);
    startAlarm(now, reason);
  }
}

void buzzerUpdate()
{
  unsigned long now = millis();

  detectFaults(now);

  bool timerFinished = timerIsFinished();
  if (timerFinished && !prevTimerFinished)
  {
    startAlarm(now, "timer finished");
  }
  prevTimerFinished = timerFinished;

  bool programFinished = programIsFinished();
  if (programFinished && !prevProgramFinished)
  {
    startAlarm(now, "program finished");
  }
  prevProgramFinished = programFinished;

  // A new START (manual or program) re-allows the target-reached beep.
  bool cooking = timerIsCookingActive();
  bool programRunning = programIsRunning();
  if ((cooking && !prevCooking) || (programRunning && !prevProgramRunning))
  {
    targetBeepDone = false;
  }
  prevCooking = cooking;
  prevProgramRunning = programRunning;

  bool targetReached = thermostatIsTargetReached();
  if (targetReached && !prevTargetReached && !targetBeepDone)
  {
    targetBeepDone = true;
    if (state != BUZZER_ALARM)
    {
      state = BUZZER_BEEP;
      patternStartMillis = now;
      Serial.println("BUZZER: target reached beep");
    }
  }
  prevTargetReached = targetReached;

  // Pattern output.
  unsigned long elapsed = now - patternStartMillis;
  bool on = false;
  if (state == BUZZER_ALARM)
  {
    if (elapsed >= BUZZER_ALARM_MAX_MS)
    {
      state = BUZZER_IDLE;
      Serial.println("BUZZER: alarm timed out");
    }
    else
    {
      on = (elapsed % BUZZER_ALARM_PERIOD_MS) < BUZZER_ALARM_ON_MS;
    }
  }
  else if (state == BUZZER_BEEP)
  {
    if (elapsed >= BUZZER_BEEP_TOTAL_MS)
    {
      state = BUZZER_IDLE;
    }
    else
    {
      on = elapsed < BUZZER_BEEP_ON_MS || elapsed >= 2UL * BUZZER_BEEP_ON_MS;
    }
  }
  writeOutput(on);
}

bool buzzerSilence()
{
  if (state == BUZZER_IDLE)
  {
    return false;
  }
  state = BUZZER_IDLE;
  writeOutput(false);
  Serial.println("BUZZER: silenced by button");
  return true;
}

bool buzzerIsAlarmActive()
{
  return state == BUZZER_ALARM;
}
