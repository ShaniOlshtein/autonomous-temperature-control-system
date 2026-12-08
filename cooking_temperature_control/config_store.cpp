// config_store.cpp
// Settings store, owner config-store. Stage 2 (decision 50). See config_store.h for the rules.
// Loop task only (not thread safe by design, decision 50).
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include "config_store.h"

// The duration setter relies on the minimum being 0 (the parameter is unsigned).
static_assert(CONFIG_TIMER_DURATION_MIN_S == 0, "configSetTimerDurationS assumes a minimum of 0");
static_assert(CONFIG_PROGRAM_HOLD_MAX_S <= CONFIG_TIMER_DURATION_MAX_S, "program hold range");

// ---- NVS layout (schema CONFIG_SCHEMA_VERSION) -----------------------------------------------
static const char* const NVS_NAMESPACE = "brewctl";
static const char* const KEY_SCHEMA = "schema"; // uint8  (PT_U8)  CONFIG_SCHEMA_VERSION
static const char* const KEY_TARGET = "tgt";    // int16  (PT_I16) 0.1 C
static const char* const KEY_HOT = "hot";       // uint8  (PT_U8)  1 = HOT, 0 = COLD
static const char* const KEY_HYST_HEAT = "hysth"; // uint16 (PT_U16) 0.1 C (schema 2)
static const char* const KEY_HYST_COOL = "hystc"; // uint16 (PT_U16) 0.1 C (schema 2)
// Schema 1 had one "hyst" key; it is erased with the namespace on the schema change (decision 64).
static const char* const KEY_TDUR = "tdur";     // uint32 (PT_U32) s
static const char* const KEY_TEN = "ten";       // uint8  (PT_U8)  1 = enabled
static const char* const KEY_PROG = "prog";     // blob   (PT_BLOB) see packProgram()

// Program blob: byte 0 = count (1..10), then per step int16 targetDeciC LE + uint32 holdS LE.
// Absent key = no program.
static const size_t PROG_STEP_BYTES = 6;
static const size_t PROG_BLOB_MAX = 1 + CONFIG_PROGRAM_MAX_STEPS * PROG_STEP_BYTES;

static const unsigned long SAVE_RETRY_MS = 60000UL;

struct Settings
{
  int16_t targetDeci;
  bool hot;
  uint16_t hystHeatDeci;
  uint16_t hystCoolDeci;
  uint32_t durationS;
  bool timerEnabled;
  uint8_t progCount;
  ProgramStep prog[CONFIG_PROGRAM_MAX_STEPS];
};

static const Settings DEFAULTS = {
    CONFIG_TARGET_DEFAULT_DECI_C, CONFIG_MODE_HOT_DEFAULT, CONFIG_HYST_HEAT_DEFAULT_DECI_C,
    CONFIG_HYST_COOL_DEFAULT_DECI_C, CONFIG_TIMER_DURATION_DEFAULT_S, CONFIG_TIMER_ENABLED_DEFAULT, 0, {}};

static inline uint8_t keyBit(ConfigKey k) { return (uint8_t)(1u << k); }
static_assert(CONFIG_KEY_PROGRAM == 6, "key masks are uint8_t and the save loop ends at CONFIG_KEY_PROGRAM");
static const uint8_t ALL_KEYS = 0x7F; // 7 keys

static Settings cur = DEFAULTS;    // values in use
static Settings stored = DEFAULTS; // what is in flash (valid only for keys in storedKnown)
static uint8_t storedKnown = ALL_KEYS;
static uint8_t dirty = 0;          // keys changed since the last save
static uint8_t wrongType = 0;      // keys found in flash with another NVS type: removed before rewrite
static unsigned long lastChangeMs = 0;
static unsigned long saveDelayMs = CONFIG_SAVE_DELAY_MS;
static bool nvsOk = false;
static Preferences prefs;
static ConfigChangeCallback changeCallback = nullptr;

// ---- Helpers ---------------------------------------------------------------------------------

static void markChanged(ConfigKey key, ConfigSource src)
{
  dirty |= keyBit(key);
  lastChangeMs = millis();
  saveDelayMs = CONFIG_SAVE_DELAY_MS;
  if (changeCallback != nullptr)
  {
    changeCallback(key, src);
  }
}

// Converts deg C to 0.1 C with the validation rules of config_store.h.
static ConfigStatus floatToDeci(float c, int32_t minDeci, int32_t maxDeci, ConfigSource src, int32_t* out)
{
  if (!isfinite(c))
  {
    return CONFIG_INVALID;
  }
  const float lo = minDeci / 10.0f;
  const float hi = maxDeci / 10.0f;
  const float tolerance = 0.001f; // float representation only; far below the 0.1 C wire unit
  if (c < lo - tolerance || c > hi + tolerance)
  {
    if (src != CONFIG_SRC_LOCAL)
    {
      return CONFIG_OUT_OF_RANGE;
    }
    c = (c < lo) ? lo : hi;
  }
  int32_t d = (int32_t)lroundf(c * 10.0f);
  if (d < minDeci)
  {
    d = minDeci;
  }
  else if (d > maxDeci)
  {
    d = maxDeci;
  }
  *out = d;
  return CONFIG_OK;
}

static bool targetDeciInRange(int32_t d)
{
  return d >= CONFIG_TARGET_MIN_DECI_C && d <= CONFIG_TARGET_MAX_DECI_C;
}

static bool programEqual(const Settings& a, const Settings& b)
{
  if (a.progCount != b.progCount)
  {
    return false;
  }
  for (uint8_t i = 0; i < a.progCount; i++)
  {
    if (a.prog[i].targetDeciC != b.prog[i].targetDeciC || a.prog[i].holdS != b.prog[i].holdS)
    {
      return false;
    }
  }
  return true;
}

static bool keyEqual(ConfigKey key, const Settings& a, const Settings& b)
{
  switch (key)
  {
  case CONFIG_KEY_TARGET: return a.targetDeci == b.targetDeci;
  case CONFIG_KEY_MODE: return a.hot == b.hot;
  case CONFIG_KEY_HYST_HEAT: return a.hystHeatDeci == b.hystHeatDeci;
  case CONFIG_KEY_HYST_COOL: return a.hystCoolDeci == b.hystCoolDeci;
  case CONFIG_KEY_TIMER_DURATION: return a.durationS == b.durationS;
  case CONFIG_KEY_TIMER_ENABLED: return a.timerEnabled == b.timerEnabled;
  case CONFIG_KEY_PROGRAM: return programEqual(a, b);
  }
  return false;
}

static size_t packProgram(const Settings& s, uint8_t* buf)
{
  buf[0] = s.progCount;
  size_t pos = 1;
  for (uint8_t i = 0; i < s.progCount; i++)
  {
    uint16_t t = (uint16_t)s.prog[i].targetDeciC;
    uint32_t h = s.prog[i].holdS;
    buf[pos++] = (uint8_t)(t & 0xFF);
    buf[pos++] = (uint8_t)(t >> 8);
    buf[pos++] = (uint8_t)(h & 0xFF);
    buf[pos++] = (uint8_t)((h >> 8) & 0xFF);
    buf[pos++] = (uint8_t)((h >> 16) & 0xFF);
    buf[pos++] = (uint8_t)((h >> 24) & 0xFF);
  }
  return pos;
}

// Returns true and fills s.prog/progCount only if the blob is fully valid.
static bool unpackProgram(const uint8_t* buf, size_t len, Settings& s)
{
  if (len < 1)
  {
    return false;
  }
  uint8_t count = buf[0];
  if (count < 1 || count > CONFIG_PROGRAM_MAX_STEPS || len != 1 + count * PROG_STEP_BYTES)
  {
    return false;
  }
  ProgramStep tmp[CONFIG_PROGRAM_MAX_STEPS];
  size_t pos = 1;
  for (uint8_t i = 0; i < count; i++)
  {
    int16_t t = (int16_t)((uint16_t)buf[pos] | ((uint16_t)buf[pos + 1] << 8));
    uint32_t h = (uint32_t)buf[pos + 2] | ((uint32_t)buf[pos + 3] << 8) | ((uint32_t)buf[pos + 4] << 16) |
                 ((uint32_t)buf[pos + 5] << 24);
    pos += PROG_STEP_BYTES;
    if (!targetDeciInRange(t) || h > CONFIG_PROGRAM_HOLD_MAX_S)
    {
      return false;
    }
    tmp[i].targetDeciC = t;
    tmp[i].holdS = h;
  }
  s.progCount = count;
  for (uint8_t i = 0; i < count; i++)
  {
    s.prog[i] = tmp[i];
  }
  return true;
}

// ---- Load ------------------------------------------------------------------------------------

static char fallbackText[96];

static void noteFallback(const char* name, const char* why)
{
  size_t used = strlen(fallbackText);
  snprintf(fallbackText + used, sizeof(fallbackText) - used, "%s%s(%s)", used ? " " : "", name, why);
}

// Key result: present and valid => value taken. Missing => default, flash state known (absent),
// NOT reported: after the first boot a key is absent simply because it was never changed from
// its default (writes happen only on a real change). Wrong type, out of range or corrupt =>
// default, reported, flash state unknown and the key is rewritten on the next save (repair).
// A wrong-type entry is removed first (see removeKey()), because an NVS put of another type does
// not replace it.
static void keyBad(ConfigKey key, const char* name, const char* why, bool typeWrong)
{
  noteFallback(name, why);
  storedKnown &= (uint8_t)~keyBit(key);
  dirty |= keyBit(key);
  if (typeWrong)
  {
    wrongType |= keyBit(key);
  }
}

static void loadAll()
{
  PreferenceType t;

  t = prefs.getType(KEY_TARGET);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_I16) keyBad(CONFIG_KEY_TARGET, KEY_TARGET, "type", true);
  else
  {
    int16_t v = prefs.getShort(KEY_TARGET, CONFIG_TARGET_DEFAULT_DECI_C);
    if (targetDeciInRange(v)) cur.targetDeci = v;
    else keyBad(CONFIG_KEY_TARGET, KEY_TARGET, "range", false);
  }

  t = prefs.getType(KEY_HOT);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_U8) keyBad(CONFIG_KEY_MODE, KEY_HOT, "type", true);
  else
  {
    uint8_t v = prefs.getUChar(KEY_HOT, CONFIG_MODE_HOT_DEFAULT ? 1 : 0);
    if (v <= 1) cur.hot = (v == 1);
    else keyBad(CONFIG_KEY_MODE, KEY_HOT, "range", false);
  }

  t = prefs.getType(KEY_HYST_HEAT);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_U16) keyBad(CONFIG_KEY_HYST_HEAT, KEY_HYST_HEAT, "type", true);
  else
  {
    uint16_t v = prefs.getUShort(KEY_HYST_HEAT, CONFIG_HYST_HEAT_DEFAULT_DECI_C);
    if (v >= CONFIG_HYST_HEAT_MIN_DECI_C && v <= CONFIG_HYST_HEAT_MAX_DECI_C) cur.hystHeatDeci = v;
    else keyBad(CONFIG_KEY_HYST_HEAT, KEY_HYST_HEAT, "range", false);
  }

  t = prefs.getType(KEY_HYST_COOL);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_U16) keyBad(CONFIG_KEY_HYST_COOL, KEY_HYST_COOL, "type", true);
  else
  {
    uint16_t v = prefs.getUShort(KEY_HYST_COOL, CONFIG_HYST_COOL_DEFAULT_DECI_C);
    if (v >= CONFIG_HYST_COOL_MIN_DECI_C && v <= CONFIG_HYST_COOL_MAX_DECI_C) cur.hystCoolDeci = v;
    else keyBad(CONFIG_KEY_HYST_COOL, KEY_HYST_COOL, "range", false);
  }

  t = prefs.getType(KEY_TDUR);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_U32) keyBad(CONFIG_KEY_TIMER_DURATION, KEY_TDUR, "type", true);
  else
  {
    uint32_t v = prefs.getUInt(KEY_TDUR, CONFIG_TIMER_DURATION_DEFAULT_S);
    if (v <= CONFIG_TIMER_DURATION_MAX_S) cur.durationS = v;
    else keyBad(CONFIG_KEY_TIMER_DURATION, KEY_TDUR, "range", false);
  }

  t = prefs.getType(KEY_TEN);
  if (t == PT_INVALID) { /* missing = default, not a fallback */ }
  else if (t != PT_U8) keyBad(CONFIG_KEY_TIMER_ENABLED, KEY_TEN, "type", true);
  else
  {
    uint8_t v = prefs.getUChar(KEY_TEN, CONFIG_TIMER_ENABLED_DEFAULT ? 1 : 0);
    if (v <= 1) cur.timerEnabled = (v == 1);
    else keyBad(CONFIG_KEY_TIMER_ENABLED, KEY_TEN, "range", false);
  }

  // Absent program key = no program (the normal case), not reported as a fallback.
  t = prefs.getType(KEY_PROG);
  if (t != PT_INVALID)
  {
    bool ok = false;
    if (t == PT_BLOB)
    {
      size_t len = prefs.getBytesLength(KEY_PROG);
      uint8_t buf[PROG_BLOB_MAX];
      if (len >= 1 && len <= PROG_BLOB_MAX && prefs.getBytes(KEY_PROG, buf, sizeof(buf)) == len)
      {
        ok = unpackProgram(buf, len, cur);
      }
    }
    if (!ok)
    {
      cur.progCount = 0;
      keyBad(CONFIG_KEY_PROGRAM, KEY_PROG, t == PT_BLOB ? "corrupt" : "type", t != PT_BLOB);
    }
  }

  // Flash content for the keys that are known (valid or absent = default).
  stored = cur;
}

static void printSummary(const char* state)
{
  Serial.printf("config: %s; target %.1f C, %s, hyst heat %.1f C cool %.1f C, timer %lu s %s, program %u steps; defaults for: %s\n",
                state, configGetTargetTemp(), cur.hot ? "HOT" : "COLD", configGetHeatHysteresisC(),
                configGetCoolHysteresisC(),
                (unsigned long)cur.durationS, cur.timerEnabled ? "ON" : "OFF", (unsigned)cur.progCount,
                fallbackText[0] ? fallbackText : "none");
}

void configInit()
{
  cur = DEFAULTS;
  stored = DEFAULTS;
  storedKnown = ALL_KEYS;
  dirty = 0;
  wrongType = 0;
  fallbackText[0] = '\0';

  nvsOk = prefs.begin(NVS_NAMESPACE, false);
  if (!nvsOk)
  {
    noteFallback("all", "NVS open failed");
    printSummary("NVS ERROR, changes are NOT saved");
    return;
  }

  PreferenceType vt = prefs.getType(KEY_SCHEMA);
  if (vt != PT_U8 || prefs.getUChar(KEY_SCHEMA, 0) != CONFIG_SCHEMA_VERSION)
  {
    // First boot (no version) or another schema: erase the namespace so no key with an old
    // meaning is ever loaded, then write the version (one flash write, only in this case).
    noteFallback("all", vt == PT_INVALID ? "no saved data" : "schema mismatch");
    prefs.clear();
    if (prefs.putUChar(KEY_SCHEMA, CONFIG_SCHEMA_VERSION) != 1)
    {
      nvsOk = false;
      printSummary("NVS ERROR (schema write failed), changes are NOT saved");
      return;
    }
    printSummary("NVS initialised");
    return;
  }

  loadAll();
  // fallbackText lists only wrong-type / out-of-range / corrupt keys here (missing keys are the
  // normal "never changed from default" case after the first boot and are not listed).
  printSummary(fallbackText[0] ? "NVS loaded WITH FALLBACKS" : "NVS loaded");
  if (dirty)
  {
    lastChangeMs = millis(); // repair the bad keys with the normal deferred save
    saveDelayMs = CONFIG_SAVE_DELAY_MS;
  }
}

// ---- Save ------------------------------------------------------------------------------------

static const char* keyName(ConfigKey key)
{
  switch (key)
  {
  case CONFIG_KEY_TARGET: return KEY_TARGET;
  case CONFIG_KEY_MODE: return KEY_HOT;
  case CONFIG_KEY_HYST_HEAT: return KEY_HYST_HEAT;
  case CONFIG_KEY_HYST_COOL: return KEY_HYST_COOL;
  case CONFIG_KEY_TIMER_DURATION: return KEY_TDUR;
  case CONFIG_KEY_TIMER_ENABLED: return KEY_TEN;
  case CONFIG_KEY_PROGRAM: return KEY_PROG;
  }
  return nullptr;
}

// Removes every entry with this name before a wrong-type repair write (N1, decision 53).
// Preferences::remove() (core 3.3.11, Preferences.cpp:87) returns true only if nvs_erase_key and
// nvs_commit succeed, false if the key is absent or on an error; so success is judged by
// isKey() afterwards, not by the return value.
// ASSUMPTION: entries of several NVS types may share one name and one erase may remove only one
// of them, so the erase is repeated (bounded) until isKey() reports the name absent.
static bool removeKey(const char* name)
{
  for (uint8_t i = 0; i < 4 && prefs.isKey(name); i++)
  {
    prefs.remove(name);
  }
  return !prefs.isKey(name);
}

static bool writeKey(ConfigKey key)
{
  switch (key)
  {
  case CONFIG_KEY_TARGET: return prefs.putShort(KEY_TARGET, cur.targetDeci) == 2;
  case CONFIG_KEY_MODE: return prefs.putUChar(KEY_HOT, cur.hot ? 1 : 0) == 1;
  case CONFIG_KEY_HYST_HEAT: return prefs.putUShort(KEY_HYST_HEAT, cur.hystHeatDeci) == 2;
  case CONFIG_KEY_HYST_COOL: return prefs.putUShort(KEY_HYST_COOL, cur.hystCoolDeci) == 2;
  case CONFIG_KEY_TIMER_DURATION: return prefs.putUInt(KEY_TDUR, cur.durationS) == 4;
  case CONFIG_KEY_TIMER_ENABLED: return prefs.putUChar(KEY_TEN, cur.timerEnabled ? 1 : 0) == 1;
  case CONFIG_KEY_PROGRAM:
    if (cur.progCount == 0)
    {
      prefs.remove(KEY_PROG);           // returns false if the key was already absent
      return !prefs.isKey(KEY_PROG);
    }
    else
    {
      uint8_t buf[PROG_BLOB_MAX];
      size_t len = packProgram(cur, buf);
      return prefs.putBytes(KEY_PROG, buf, len) == len;
    }
  }
  return false;
}

void configUpdate()
{
  if (dirty == 0 || !nvsOk)
  {
    return;
  }
  if ((unsigned long)(millis() - lastChangeMs) < saveDelayMs)
  {
    return;
  }

  uint8_t failed = 0;
  uint8_t written = 0;
  for (uint8_t k = CONFIG_KEY_TARGET; k <= CONFIG_KEY_PROGRAM; k++)
  {
    ConfigKey key = (ConfigKey)k;
    if (!(dirty & keyBit(key)))
    {
      continue;
    }
    if ((storedKnown & keyBit(key)) && keyEqual(key, cur, stored))
    {
      continue; // changed and changed back: flash already holds this value
    }
    bool removed = true;
    if (wrongType & keyBit(key))
    {
      removed = removeKey(keyName(key));
      if (removed)
      {
        wrongType &= (uint8_t)~keyBit(key); // name now absent; a failed write below just retries
      }
    }
    if (removed && writeKey(key))
    {
      written |= keyBit(key);
      storedKnown |= keyBit(key);
      switch (key)
      {
      case CONFIG_KEY_TARGET: stored.targetDeci = cur.targetDeci; break;
      case CONFIG_KEY_MODE: stored.hot = cur.hot; break;
      case CONFIG_KEY_HYST_HEAT: stored.hystHeatDeci = cur.hystHeatDeci; break;
      case CONFIG_KEY_HYST_COOL: stored.hystCoolDeci = cur.hystCoolDeci; break;
      case CONFIG_KEY_TIMER_DURATION: stored.durationS = cur.durationS; break;
      case CONFIG_KEY_TIMER_ENABLED: stored.timerEnabled = cur.timerEnabled; break;
      case CONFIG_KEY_PROGRAM:
        stored.progCount = cur.progCount;
        for (uint8_t i = 0; i < cur.progCount; i++) stored.prog[i] = cur.prog[i];
        break;
      }
    }
    else
    {
      failed |= keyBit(key);
      storedKnown &= (uint8_t)~keyBit(key);
    }
  }

  dirty = failed;
  if (failed)
  {
    lastChangeMs = millis();
    saveDelayMs = SAVE_RETRY_MS;
    Serial.printf("config: NVS save FAILED (key mask 0x%02X), retry in %lu s\n", failed, SAVE_RETRY_MS / 1000UL);
  }
  else if (written)
  {
    Serial.printf("config: saved to NVS (key mask 0x%02X)\n", written);
  }
}

// ---- Settings --------------------------------------------------------------------------------

float configGetTargetTemp()
{
  return cur.targetDeci / 10.0f;
}

ConfigStatus configSetTargetTemp(float c, ConfigSource src)
{
  int32_t d;
  ConfigStatus st = floatToDeci(c, CONFIG_TARGET_MIN_DECI_C, CONFIG_TARGET_MAX_DECI_C, src, &d);
  if (st != CONFIG_OK)
  {
    return st;
  }
  if (d != cur.targetDeci)
  {
    cur.targetDeci = (int16_t)d;
    markChanged(CONFIG_KEY_TARGET, src);
  }
  return CONFIG_OK;
}

bool configGetIsHot()
{
  return cur.hot;
}

ConfigStatus configSetIsHot(bool hot, ConfigSource src)
{
  if (hot != cur.hot)
  {
    cur.hot = hot;
    markChanged(CONFIG_KEY_MODE, src);
  }
  return CONFIG_OK;
}

float configGetHeatHysteresisC()
{
  return cur.hystHeatDeci / 10.0f;
}

ConfigStatus configSetHeatHysteresisC(float c, ConfigSource src)
{
  int32_t d;
  ConfigStatus st = floatToDeci(c, CONFIG_HYST_HEAT_MIN_DECI_C, CONFIG_HYST_HEAT_MAX_DECI_C, src, &d);
  if (st != CONFIG_OK)
  {
    return st;
  }
  if (d != cur.hystHeatDeci)
  {
    cur.hystHeatDeci = (uint16_t)d;
    markChanged(CONFIG_KEY_HYST_HEAT, src);
  }
  return CONFIG_OK;
}

float configGetCoolHysteresisC()
{
  return cur.hystCoolDeci / 10.0f;
}

ConfigStatus configSetCoolHysteresisC(float c, ConfigSource src)
{
  int32_t d;
  ConfigStatus st = floatToDeci(c, CONFIG_HYST_COOL_MIN_DECI_C, CONFIG_HYST_COOL_MAX_DECI_C, src, &d);
  if (st != CONFIG_OK)
  {
    return st;
  }
  if (d != cur.hystCoolDeci)
  {
    cur.hystCoolDeci = (uint16_t)d;
    markChanged(CONFIG_KEY_HYST_COOL, src);
  }
  return CONFIG_OK;
}

uint32_t configGetTimerDurationS()
{
  return cur.durationS;
}

ConfigStatus configSetTimerDurationS(uint32_t s, ConfigSource src)
{
  if (s > CONFIG_TIMER_DURATION_MAX_S)
  {
    if (src != CONFIG_SRC_LOCAL)
    {
      return CONFIG_OUT_OF_RANGE;
    }
    s = CONFIG_TIMER_DURATION_MAX_S;
  }
  if (s != cur.durationS)
  {
    cur.durationS = s;
    markChanged(CONFIG_KEY_TIMER_DURATION, src);
  }
  return CONFIG_OK;
}

bool configGetTimerEnabled()
{
  return cur.timerEnabled;
}

ConfigStatus configSetTimerEnabled(bool on, ConfigSource src)
{
  if (on != cur.timerEnabled)
  {
    cur.timerEnabled = on;
    markChanged(CONFIG_KEY_TIMER_ENABLED, src);
  }
  return CONFIG_OK;
}

void configResetDefaults(ConfigSource src)
{
  configSetTargetTemp(CONFIG_TARGET_DEFAULT_C, src);
  configSetIsHot(CONFIG_MODE_HOT_DEFAULT, src);
  configSetHeatHysteresisC(CONFIG_HYST_HEAT_DEFAULT_C, src);
  configSetCoolHysteresisC(CONFIG_HYST_COOL_DEFAULT_C, src);
  configSetTimerDurationS(CONFIG_TIMER_DURATION_DEFAULT_S, src);
  configSetTimerEnabled(CONFIG_TIMER_ENABLED_DEFAULT, src);
  configClearProgram(src);
}

void configSetChangeCallback(ConfigChangeCallback cb)
{
  changeCallback = cb;
}

// ---- Program ---------------------------------------------------------------------------------

ConfigStatus configSetProgram(const ProgramStep* steps, uint8_t count, ConfigSource src)
{
  if (steps == nullptr || count < 1 || count > CONFIG_PROGRAM_MAX_STEPS)
  {
    return CONFIG_INVALID;
  }
  for (uint8_t i = 0; i < count; i++)
  {
    if (!targetDeciInRange(steps[i].targetDeciC) || steps[i].holdS > CONFIG_PROGRAM_HOLD_MAX_S)
    {
      return CONFIG_OUT_OF_RANGE;
    }
  }
  Settings next = cur;
  next.progCount = count;
  for (uint8_t i = 0; i < count; i++)
  {
    next.prog[i] = steps[i];
  }
  if (!programEqual(next, cur))
  {
    cur.progCount = count;
    for (uint8_t i = 0; i < count; i++)
    {
      cur.prog[i] = steps[i];
    }
    markChanged(CONFIG_KEY_PROGRAM, src);
  }
  return CONFIG_OK;
}

uint8_t configGetProgram(ProgramStep* out, uint8_t maxSteps)
{
  if (out != nullptr)
  {
    uint8_t n = (cur.progCount < maxSteps) ? cur.progCount : maxSteps;
    for (uint8_t i = 0; i < n; i++)
    {
      out[i] = cur.prog[i];
    }
  }
  return cur.progCount;
}

void configClearProgram(ConfigSource src)
{
  if (cur.progCount != 0)
  {
    cur.progCount = 0;
    markChanged(CONFIG_KEY_PROGRAM, src);
  }
}
