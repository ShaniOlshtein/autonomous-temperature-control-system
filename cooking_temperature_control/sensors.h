#pragma once
// DS18B20 temperature sensors (non-blocking reads). Owner: control-logic.
// Stage 1 (decision 46): sensors are addressed by the ROM address found at boot (fixes E9),
// every sensor is validated, and faults are reported. OneWire / DallasTemperature objects are
// private to sensors.cpp. Sensor numbers 1..TEMP_SENSOR_COUNT follow the OneWire search order
// at boot (deterministic for a given set of sensors; a replaced sensor can change the numbering).
#include <stdint.h>

// Starts the bus, prints the device count and the ROM address of each sensor, stores the
// addresses, and requests the first conversion without blocking.
void sensorsInit();

// Reads the results 750 ms after a request (by address), validates them, prints the per-sensor
// lines, and starts a new request every 2000 ms.
void sensorsUpdate();

// Average of the sensors in C. NAN when sensorsOk() is false (any fault) or before the first read.
// Used for control even when the sensors differ a lot (decision 67).
// (Name kept from Stage 0: display_ui.cpp calls it.)
float sensorsGetCurrentTemp();

// Hottest VALID sensor of the latest read, in C (used by the hard limit). Still valid when another
// sensor is faulty. NAN when no sensor was valid in the latest read, or the latest read is older
// than SAFETY_SENSOR_STALE_MS.
float sensorsGetHottestTemp();

// Coldest VALID sensor of the latest read, in C (used by the hard minimum, decision 64). Still valid
// when another sensor is faulty. NAN when no sensor was valid in the latest read, or the latest read
// is older than SAFETY_SENSOR_STALE_MS.
float sensorsGetColdestTemp();

// True when sensor `index` (0-based, < TEMP_SENSOR_COUNT) is faulty: not found at boot, or its
// latest reading was invalid. Out-of-range index => true.
bool sensorsIsSensorFault(uint8_t index);

// Temperature of sensor `index` (0-based, index 0 = sensor 1) in C. NAN when the index is out of
// range, the sensor was not found at boot, its latest reading was invalid, or the latest read is
// older than SAFETY_SENSOR_STALE_MS (same ageing rule as sensorsGetHottestTemp()). Decision 68.
float sensorsGetSensorTemp(uint8_t index);

// WARNING only (decision 67): true when the latest read had all sensors valid and they differ by
// more than SAFETY_SENSOR_WARN_DIFF_C. Feeds status bit 2 only; never a fault, never turns the relay OFF.
bool sensorsIsDisagree();

// True when there was no reading with all sensors valid for SAFETY_SENSOR_STALE_MS, counted from
// sensorsInit(). The difference between the sensors does not matter (decision 67).
bool sensorsIsStale();

// True only when all TEMP_SENSOR_COUNT sensors were found at boot, the latest read had every
// sensor valid, and the data is not stale. The difference between the sensors does not matter
// (decision 67). The relay may be ON only when true.
bool sensorsOk();
