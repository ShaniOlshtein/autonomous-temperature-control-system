// config_store.h
// Thin settings holder, owner config-store. Stage 1 (decision 45): named ranges for the
// target temperature and the hysteresis live here (single source of truth for ranges).
// The full settings table, status codes, NVS, thread safety and the conflict rule come
// in Stage 2. This file does not include safety.h: the hard limits in safety.h clamp
// independently (hard max 105 C is above CONFIG_TARGET_MAX_C).
#pragma once

// Target temperature range and default in degrees C (decision 45).
constexpr float CONFIG_TARGET_MIN_C = 0.0f;
constexpr float CONFIG_TARGET_MAX_C = 100.0f;
constexpr float CONFIG_TARGET_DEFAULT_C = 65.0f;

// Hysteresis range and default in degrees C (decision 45). Heater ON at
// temp <= target - hysteresis, OFF at temp >= target (thermostat.*).
// No setter yet (no writer exists); the range is used from Stage 2 on.
constexpr float CONFIG_HYSTERESIS_MIN_C = 0.2f;
constexpr float CONFIG_HYSTERESIS_MAX_C = 10.0f;
constexpr float CONFIG_HYSTERESIS_DEFAULT_C = 0.5f;

// Returns the current target temperature in degrees C
// (always within CONFIG_TARGET_MIN_C..CONFIG_TARGET_MAX_C).
float configGetTargetTemp();

// Stores the target temperature, clamped to CONFIG_TARGET_MIN_C..CONFIG_TARGET_MAX_C
// (fixes quirk E6: no upper limit before). A NaN value is ignored (previous value kept).
void configSetTargetTemp(float value);

// Returns the hysteresis in degrees C (Stage 1: always CONFIG_HYSTERESIS_DEFAULT_C).
float configGetHysteresisC();

// Returns true for HOT, false for COLD. COLD = all outputs OFF (decision 45; no cooler).
bool configGetIsHot();

// Stores the HOT/COLD mode (true = HOT).
void configSetIsHot(bool hot);
