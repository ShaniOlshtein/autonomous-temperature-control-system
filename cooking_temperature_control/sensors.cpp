// DS18B20 temperature sensors (non-blocking reads). Owner: control-logic.
// Stage 1 (decision 46): read by ROM address found at boot (E9), per-sensor validation,
// stale detection, and a large-difference WARNING (decision 67: never a fault). Timing unchanged: read 750 ms after a request, new request
// every 2000 ms.
#include <Arduino.h>
#include <math.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "pins.h"
#include "safety.h"
#include "sensors.h"

static OneWire oneWire(TEMP_SENSOR_PIN);
static DallasTemperature temperatureSensor(&oneWire);

static const unsigned long SENSOR_CONVERSION_MS = 750;  // DS18B20 12-bit conversion time
static const unsigned long SENSOR_REQUEST_PERIOD_MS = 2000;

// Validity limits (decision 46). -55..125 C is the DS18B20 measuring range.
static const float SENSOR_MIN_VALID_C = -55.0f;
static const float SENSOR_MAX_VALID_C = 125.0f;
static const float SENSOR_POWER_ON_VALUE_C = 85.0f;     // DS18B20 power-on reset value of the scratchpad
static const float SENSOR_POWER_ON_MAX_JUMP_C = 10.0f;  // 85.0 accepted only if the previous valid reading was within this

static DeviceAddress sensorAddress[TEMP_SENSOR_COUNT];
static bool sensorFound[TEMP_SENSOR_COUNT] = {};
static bool allSensorsFound = false;

static float sensorTemp[TEMP_SENSOR_COUNT];
static bool sensorValid[TEMP_SENSOR_COUNT] = {};
static float previousTemp[TEMP_SENSOR_COUNT];
static bool previousValid[TEMP_SENSOR_COUNT] = {};

static float averageTemp = NAN;   // average of the latest read when all sensors are valid, else NAN
static float hottestTemp = NAN;   // hottest valid sensor of the latest read, else NAN
static float coldestTemp = NAN;   // coldest valid sensor of the latest read, else NAN (decision 64)
static bool latestReadOk = false; // all sensors valid in the latest read (difference does not matter, decision 67)
static bool disagree = false;     // WARNING only: all valid and max - min > SAFETY_SENSOR_WARN_DIFF_C
static unsigned long lastFullyValidMillis = 0;
static unsigned long lastReadMillis = 0;          // time of the latest read (valid or not)

static unsigned long temperatureRequestMillis = 0;
static bool temperatureConversionPending = false;

static void printAddress(const DeviceAddress address)
{
  for (uint8_t i = 0; i < 8; i++)
  {
    if (address[i] < 0x10)
    {
      Serial.print("0");
    }
    Serial.print(address[i], HEX);
  }
}

// Decision 46: invalid = disconnected (-127) / library error codes, NaN, outside -55..125,
// or exactly 85.0 when the previous reading of this sensor was invalid or more than 10 C away.
static bool isReadingValid(uint8_t index, float measured)
{
  if (isnan(measured) || measured == DEVICE_DISCONNECTED_C)
  {
    return false;
  }
  if (measured < SENSOR_MIN_VALID_C || measured > SENSOR_MAX_VALID_C)
  {
    return false; // also catches the library's -250..-254 fault codes
  }
  if (measured == SENSOR_POWER_ON_VALUE_C)
  {
    if (!previousValid[index] || fabsf(measured - previousTemp[index]) > SENSOR_POWER_ON_MAX_JUMP_C)
    {
      // ASSUMPTION: a real temperature of exactly 85.0 right after an invalid reading stays rejected
      // until the reading moves off 85.0 (fail-safe direction: heater stays OFF).
      return false;
    }
  }
  return true;
}

void sensorsInit()
{
  temperatureSensor.begin();
  uint8_t deviceCount = temperatureSensor.getDeviceCount();
  Serial.print("OneWire devices found: ");
  Serial.println(deviceCount);
  if (deviceCount > TEMP_SENSOR_COUNT)
  {
    // ASSUMPTION: extra devices are ignored; the first TEMP_SENSOR_COUNT in search order are used.
    Serial.println("WARNING: more OneWire devices than TEMP_SENSOR_COUNT; extra devices ignored");
  }

  allSensorsFound = true;
  for (uint8_t i = 0; i < TEMP_SENSOR_COUNT; i++)
  {
    sensorTemp[i] = NAN;
    previousTemp[i] = NAN;
    sensorFound[i] = temperatureSensor.getAddress(sensorAddress[i], i);
    Serial.print("Temperature sensor ");
    Serial.print(i + 1);
    if (sensorFound[i])
    {
      Serial.print(" address: ");
      printAddress(sensorAddress[i]);
      Serial.println();
    }
    else
    {
      Serial.println(": NOT FOUND (fault until reboot)");
      allSensorsFound = false;
    }
  }

  temperatureSensor.setWaitForConversion(false);
  temperatureSensor.requestTemperatures();
  temperatureRequestMillis = millis();
  temperatureConversionPending = true;
  lastFullyValidMillis = temperatureRequestMillis; // stale timer counts from boot
  lastReadMillis = temperatureRequestMillis;
}

void sensorsUpdate()
{
  unsigned long now = millis();

  if (temperatureConversionPending && now - temperatureRequestMillis >= SENSOR_CONVERSION_MS)
  {
    float temperatureSum = 0.0f;
    int validSensorCount = 0;
    float minValid = NAN;
    float maxValid = NAN;

    for (uint8_t i = 0; i < TEMP_SENSOR_COUNT; i++)
    {
      float measured = sensorFound[i] ? temperatureSensor.getTempC(sensorAddress[i]) : DEVICE_DISCONNECTED_C;
      bool valid = sensorFound[i] && isReadingValid(i, measured);

      sensorValid[i] = valid;
      sensorTemp[i] = valid ? measured : NAN;
      previousValid[i] = valid;
      previousTemp[i] = valid ? measured : NAN;

      Serial.print("Temperature sensor ");
      Serial.print(i + 1);
      if (valid)
      {
        temperatureSum += measured;
        validSensorCount++;
        minValid = (validSensorCount == 1 || measured < minValid) ? measured : minValid;
        maxValid = (validSensorCount == 1 || measured > maxValid) ? measured : maxValid;
        Serial.print(": ");
        Serial.print(measured);
        Serial.println(" C");
      }
      else if (!sensorFound[i])
      {
        Serial.println(": NOT FOUND");
      }
      else if (measured == DEVICE_DISCONNECTED_C)
      {
        Serial.println(": DISCONNECTED");
      }
      else
      {
        Serial.print(": INVALID (");
        Serial.print(measured);
        Serial.println(")");
      }
    }

    bool allValid = allSensorsFound && validSensorCount == TEMP_SENSOR_COUNT;
    // Decision 67: a difference is a warning only (status bit 2); it never blocks control.
    disagree = allValid && (maxValid - minValid) > SAFETY_SENSOR_WARN_DIFF_C;
    latestReadOk = allValid;
    hottestTemp = validSensorCount > 0 ? maxValid : NAN;
    coldestTemp = validSensorCount > 0 ? minValid : NAN;
    averageTemp = allValid ? temperatureSum / validSensorCount : NAN;
    lastReadMillis = now;
    if (latestReadOk)
    {
      lastFullyValidMillis = now;
    }

    Serial.print("Valid temperature sensors: ");
    Serial.print(validSensorCount);
    Serial.print("/");
    Serial.print(TEMP_SENSOR_COUNT);
    if (disagree)
    {
      Serial.print(" DIFF>20");
    }
    Serial.println();

    temperatureConversionPending = false;
  }

  if (!temperatureConversionPending && now - temperatureRequestMillis >= SENSOR_REQUEST_PERIOD_MS)
  {
    temperatureSensor.requestTemperatures();
    temperatureRequestMillis = now;
    temperatureConversionPending = true;
  }
}

bool sensorsIsStale()
{
  return millis() - lastFullyValidMillis >= SAFETY_SENSOR_STALE_MS;
}

bool sensorsOk()
{
  return allSensorsFound && latestReadOk && !sensorsIsStale();
}

float sensorsGetCurrentTemp()
{
  return sensorsOk() ? averageTemp : NAN;
}

float sensorsGetHottestTemp()
{
  // Aged by the latest read (valid or not), so one good sensor still feeds the hard limit while
  // the other one is faulty.
  return (millis() - lastReadMillis >= SAFETY_SENSOR_STALE_MS) ? NAN : hottestTemp;
}

float sensorsGetColdestTemp()
{
  // Same ageing rule as sensorsGetHottestTemp() (feeds the hard minimum, decision 64).
  return (millis() - lastReadMillis >= SAFETY_SENSOR_STALE_MS) ? NAN : coldestTemp;
}

float sensorsGetSensorTemp(uint8_t index)
{
  if (index >= TEMP_SENSOR_COUNT || !sensorFound[index] || !sensorValid[index])
  {
    return NAN;
  }
  // Same ageing rule as sensorsGetHottestTemp() (decision 68).
  return (millis() - lastReadMillis >= SAFETY_SENSOR_STALE_MS) ? NAN : sensorTemp[index];
}

bool sensorsIsSensorFault(uint8_t index)
{
  if (index >= TEMP_SENSOR_COUNT)
  {
    return true;
  }
  return !sensorFound[index] || !sensorValid[index];
}

bool sensorsIsDisagree()
{
  return disagree;
}
