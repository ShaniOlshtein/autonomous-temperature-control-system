// config_store.h
// Settings store, owner config-store. Stage 2 (decision 50).
// Single source of truth for every setting's type, unit, default and range (decision 7):
// the BLE spec and the UI never repeat these numbers.
//
// Settings (type / unit / default / range):
//   target temperature   float, deg C (stored in 0.1 C)   65.0      -5.0 .. 100.0
//   mode HOT/COLD        bool (true = HOT)                HOT       -
//   heat hysteresis      float, deg C (stored in 0.1 C)   3.0       0.2 .. 10.0
//   cool hysteresis      float, deg C (stored in 0.1 C)   2.0       0.2 .. 10.0
//   timer duration       uint32, seconds                  230       0 .. 359999
//   timer enabled        bool                             false     -
//   program (decision 47) up to 10 steps {target 0.1 C, hold s}; none by default
// The timer DURATION is a setting (saved). The REMAINING time is runtime state in timer.*
// and is never stored here (decision 13).
//
// Validation rules (only here; decision 7):
//   - NaN / +-inf => CONFIG_INVALID, no change (any source).
//   - Out of range from CONFIG_SRC_LOCAL (buttons/display): clamped to the nearest limit and
//     CONFIG_OK is returned (today's button behaviour: the value stops at the limit).
//   - Out of range from CONFIG_SRC_BLE or CONFIG_SRC_INTERNAL: CONFIG_OUT_OF_RANGE, no change.
//   - Temperatures are rounded to 0.1 C (the BLE wire unit) before they are stored.
//   - A program is never clamped (any source): invalid => error status, stored program unchanged.
// Hard limits: the target range is checked at compile time against SAFETY_HARD_MAX_C and
// SAFETY_HARD_MIN_C (safety.h, read only). safety.* still clamps independently at run time.
//
// Conflict rule (decision 9): last write wins. Every real change (new value differs from the
// old one) from any source calls the one change callback with the key and the source, so BLE
// can notify the phone and skip echoes of its own writes.
//
// Persistence: NVS via Preferences (core 3.3.11), namespace "brewctl", schema version key.
// Missing keys use the default silently (after the first boot they are simply unchanged defaults);
// wrong-type, out-of-range or corrupt keys fall back to the default and are reported in one
// Serial line by configInit(). Flash is written only from configUpdate(), CONFIG_SAVE_DELAY_MS
// after the last change, and only for keys whose value differs from what is in flash.
//
// THREADING: NOT thread safe, by design (decision 50). Every function must be called from the
// Arduino loop task only (setup()/loop()). BLE never calls setters from its own task: ble_service
// queues writes and applies them from loop(). The change callback runs in the caller's context
// (loop task) and must not call any config setter.
#pragma once
#include <stdint.h>
#include "safety.h"

// ---- Ranges and defaults --------------------------------------------------------------------

// Target temperature, 0.1 C units and C (decisions 45, 63, 64).
constexpr int16_t CONFIG_TARGET_MIN_DECI_C = -50;
constexpr int16_t CONFIG_TARGET_MAX_DECI_C = 1000;
constexpr int16_t CONFIG_TARGET_DEFAULT_DECI_C = 650;
constexpr float CONFIG_TARGET_MIN_C = CONFIG_TARGET_MIN_DECI_C / 10.0f;
constexpr float CONFIG_TARGET_MAX_C = CONFIG_TARGET_MAX_DECI_C / 10.0f;
constexpr float CONFIG_TARGET_DEFAULT_C = CONFIG_TARGET_DEFAULT_DECI_C / 10.0f;

static_assert(CONFIG_TARGET_MAX_C < SAFETY_HARD_MAX_C,
              "CONFIG_TARGET_MAX_C must stay below the hard limit SAFETY_HARD_MAX_C (safety.h)");
static_assert(CONFIG_TARGET_MIN_C > SAFETY_HARD_MIN_C,
              "CONFIG_TARGET_MIN_C must stay above the hard limit SAFETY_HARD_MIN_C (safety.h)");
static_assert(CONFIG_TARGET_MIN_DECI_C <= CONFIG_TARGET_DEFAULT_DECI_C &&
              CONFIG_TARGET_DEFAULT_DECI_C <= CONFIG_TARGET_MAX_DECI_C, "target default out of range");

// Mode default: true = HOT. false = COLD = COOL control with the single relay (decision 62).
constexpr bool CONFIG_MODE_HOT_DEFAULT = true;

// Heat hysteresis, 0.1 C units and C (decisions 62, 64). HEAT: relay ON at temp <= target -
// heat hysteresis, OFF at temp >= target (thermostat.*). Changed over BLE only (decision 62).
constexpr uint16_t CONFIG_HYST_HEAT_MIN_DECI_C = 2;
constexpr uint16_t CONFIG_HYST_HEAT_MAX_DECI_C = 100;
constexpr uint16_t CONFIG_HYST_HEAT_DEFAULT_DECI_C = 30;
constexpr float CONFIG_HYST_HEAT_MIN_C = CONFIG_HYST_HEAT_MIN_DECI_C / 10.0f;
constexpr float CONFIG_HYST_HEAT_MAX_C = CONFIG_HYST_HEAT_MAX_DECI_C / 10.0f;
constexpr float CONFIG_HYST_HEAT_DEFAULT_C = CONFIG_HYST_HEAT_DEFAULT_DECI_C / 10.0f;
static_assert(CONFIG_HYST_HEAT_MIN_DECI_C <= CONFIG_HYST_HEAT_DEFAULT_DECI_C &&
              CONFIG_HYST_HEAT_DEFAULT_DECI_C <= CONFIG_HYST_HEAT_MAX_DECI_C, "heat hysteresis default out of range");

// Cool hysteresis, 0.1 C units and C (decisions 62, 64). COOL: relay ON at temp >= target +
// cool hysteresis, OFF at temp <= target (thermostat.*). Changed over BLE only (decision 62).
constexpr uint16_t CONFIG_HYST_COOL_MIN_DECI_C = 2;
constexpr uint16_t CONFIG_HYST_COOL_MAX_DECI_C = 100;
constexpr uint16_t CONFIG_HYST_COOL_DEFAULT_DECI_C = 20;
constexpr float CONFIG_HYST_COOL_MIN_C = CONFIG_HYST_COOL_MIN_DECI_C / 10.0f;
constexpr float CONFIG_HYST_COOL_MAX_C = CONFIG_HYST_COOL_MAX_DECI_C / 10.0f;
constexpr float CONFIG_HYST_COOL_DEFAULT_C = CONFIG_HYST_COOL_DEFAULT_DECI_C / 10.0f;
static_assert(CONFIG_HYST_COOL_MIN_DECI_C <= CONFIG_HYST_COOL_DEFAULT_DECI_C &&
              CONFIG_HYST_COOL_DEFAULT_DECI_C <= CONFIG_HYST_COOL_MAX_DECI_C, "cool hysteresis default out of range");

// Timer duration in seconds (decision 45). 359999 s = 99:59:59. Default 230 = today's start value.
constexpr uint32_t CONFIG_TIMER_DURATION_MIN_S = 0;
constexpr uint32_t CONFIG_TIMER_DURATION_MAX_S = 359999UL;
constexpr uint32_t CONFIG_TIMER_DURATION_DEFAULT_S = 230UL;
static_assert(CONFIG_TIMER_DURATION_DEFAULT_S <= CONFIG_TIMER_DURATION_MAX_S, "duration default out of range");

// Timer enabled default: false = today's boot state.
constexpr bool CONFIG_TIMER_ENABLED_DEFAULT = false;

// Program (decision 47).
constexpr uint8_t CONFIG_PROGRAM_MAX_STEPS = 10;
constexpr uint32_t CONFIG_PROGRAM_HOLD_MAX_S = 359999UL;

// NVS save debounce: flash is written this long after the LAST change (wear protection).
constexpr unsigned long CONFIG_SAVE_DELAY_MS = 5000UL;

// NVS schema version. Stored data with another version is erased and defaults are used.
// 2 (decision 64): one "hyst" key replaced by "hysth"/"hystc", target min -5.0 C. No migration:
// the first boot after the update resets all saved settings to defaults once.
constexpr uint8_t CONFIG_SCHEMA_VERSION = 2;

// ---- Types ----------------------------------------------------------------------------------

enum ConfigStatus : uint8_t { CONFIG_OK = 0, CONFIG_OUT_OF_RANGE, CONFIG_INVALID };
enum ConfigSource : uint8_t { CONFIG_SRC_LOCAL = 0, CONFIG_SRC_BLE, CONFIG_SRC_INTERNAL };
enum ConfigKey : uint8_t {
  CONFIG_KEY_TARGET,
  CONFIG_KEY_MODE,
  CONFIG_KEY_HYST_HEAT,
  CONFIG_KEY_HYST_COOL,
  CONFIG_KEY_TIMER_DURATION,
  CONFIG_KEY_TIMER_ENABLED,
  CONFIG_KEY_PROGRAM   // must stay last (the save loop runs from CONFIG_KEY_TARGET to here)
};
typedef void (*ConfigChangeCallback)(ConfigKey key, ConfigSource source);

// One program step: target in 0.1 C (CONFIG_TARGET_MIN_DECI_C..CONFIG_TARGET_MAX_DECI_C),
// hold time in s (0..CONFIG_PROGRAM_HOLD_MAX_S).
struct ProgramStep {
  int16_t targetDeciC;
  uint32_t holdS;
};

// ---- Lifecycle ------------------------------------------------------------------------------

// Call once in setup() (after Serial.begin, before any reader). Loads NVS. Missing keys use the
// default silently (after the first boot they are simply unchanged defaults); wrong-type,
// out-of-range or corrupt keys fall back to the default and are reported in one Serial line by
// configInit() (such a key is rewritten by the next save).
// Missing or different schema version => namespace erased, all defaults. NVS cannot be opened
// => defaults, nothing is ever saved. Prints exactly one Serial summary line. Does not call the
// change callback. Before configInit() all getters return the defaults.
void configInit();

// Call every loop() pass. Writes changed keys to NVS CONFIG_SAVE_DELAY_MS after the last change.
// On a write failure it prints one line and retries after 60 s. Never writes otherwise.
void configUpdate();

// ---- Settings (getters always return an in-range value) -------------------------------------

float configGetTargetTemp();   // deg C, multiple of 0.1
ConfigStatus configSetTargetTemp(float c, ConfigSource src = CONFIG_SRC_LOCAL);

bool configGetIsHot();         // true = HOT, false = COLD
ConfigStatus configSetIsHot(bool hot, ConfigSource src = CONFIG_SRC_LOCAL);   // always CONFIG_OK

// Two hysteresis settings (decision 62). Per decision 62 only BLE changes them; the setters
// still follow the source rules above (no source is refused here).
float configGetHeatHysteresisC();  // deg C, multiple of 0.1
ConfigStatus configSetHeatHysteresisC(float c, ConfigSource src = CONFIG_SRC_LOCAL);

float configGetCoolHysteresisC();  // deg C, multiple of 0.1
ConfigStatus configSetCoolHysteresisC(float c, ConfigSource src = CONFIG_SRC_LOCAL);

uint32_t configGetTimerDurationS();
// NOTE for callers: the parameter is unsigned. Compute "duration - step" in a signed type and
// stop at 0 before calling; a wrapped negative value is a huge number and a LOCAL write clamps
// it to CONFIG_TIMER_DURATION_MAX_S.
ConfigStatus configSetTimerDurationS(uint32_t s, ConfigSource src = CONFIG_SRC_LOCAL);

bool configGetTimerEnabled();
ConfigStatus configSetTimerEnabled(bool on, ConfigSource src = CONFIG_SRC_LOCAL);   // always CONFIG_OK

// Restores every setting above to its default AND clears the stored program (ASSUMPTION:
// "reset to defaults" includes the program). Calls the callback once per key that changed.
// Never touches safety limits (they are compile-time constants in safety.h).
void configResetDefaults(ConfigSource src);

// One listener (BLE). nullptr removes it. Called after every real change, from any source,
// in the caller's (loop task) context. The callback must not call config setters.
void configSetChangeCallback(ConfigChangeCallback cb);

// ---- Program (decision 47) ------------------------------------------------------------------

// Stores the active program. count 1..CONFIG_PROGRAM_MAX_STEPS and steps != nullptr, else
// CONFIG_INVALID; any target outside the target range or hold > CONFIG_PROGRAM_HOLD_MAX_S =>
// CONFIG_OUT_OF_RANGE. On any error the stored program is unchanged (no clamping, any source).
// Saved to NVS deferred like the settings. Callback key CONFIG_KEY_PROGRAM on a real change.
ConfigStatus configSetProgram(const ProgramStep* steps, uint8_t count, ConfigSource src);

// Copies up to maxSteps steps into out (out may be nullptr when maxSteps is 0) and returns the
// stored step count (0 = no program).
uint8_t configGetProgram(ProgramStep* out, uint8_t maxSteps);

// Removes the stored program (no-op if none). Callback on a real change.
void configClearProgram(ConfigSource src);
