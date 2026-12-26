// BLE GATT service (Stage 3, decision 52). Owner: ble-service.
// Contract: docs/ble_spec.md (wire format and security). Ranges and defaults: config_store.h only.
//
// Library: BLE library bundled with ESP32 core 3.3.11 (NimBLE host on the ESP32-S3). Every API used
// here was checked against that library's sources (see the ble-service report to the Lead).
//
// Threading model:
//  - BLE callbacks (NimBLE host task) only: copy a write into a portMUX-guarded queue, set atomic
//    flags, and (onRead) copy the canonical value snapshot into the characteristic being read.
//    No Serial, no config_store call, no cooking call, no notify.
//  - Everything else runs in the loop task (bleServiceInit / bleServiceUpdate / getters).
//  - Writable characteristics (ids 1-8): after bleServiceInit() their value is changed ONLY in the
//    NimBLE host task (by the library just before onWrite, BLECharacteristic.cpp:978, and by our
//    onRead). The loop task never calls setValue() on them; it only updates s_snap (s_snapMux).
//    So the written bytes cannot be replaced before onWrite copies them, and no lock is needed there.
//  - Live / Event are not writable: only the loop task calls setValue()/notify() on them.
//
// This module never touches a relay or a pin.
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include <atomic>
#include "sdkconfig.h"
#include <BLEDevice.h>
#include "esp_mac.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"

#include "ble_service.h"
#include "config_store.h"
#include "cooking.h"
#include "safety.h"
#include "sensors.h"
#include "timer.h"
#include "program.h"

#if !defined(CONFIG_NIMBLE_ENABLED)
#error "ble_service.cpp is written for the NimBLE host of the core 3.3.11 BLE library (ESP32-S3)"
#endif

namespace
{

// ---- Wire format (docs/ble_spec.md) ---------------------------------------------------------

const char* const kServiceUuid       = "68fda9ea-ea0f-44dd-bbcd-6dbcf317ff2a";
const char* const kTargetUuid        = "9f146af9-ddd7-4c7a-9df9-2fb9808a7ffd";
const char* const kModeUuid          = "fd8eafb4-ef11-4a40-9714-8977557c1820";
const char* const kHeatHystUuid      = "6c81fd81-df6e-462d-95c9-82d2d4b51c75";   // id 3 (was "Hysteresis")
const char* const kCoolHystUuid      = "6e259bc4-029f-4156-9351-29cdcf4f3cfa";   // id 8 (decision 64)
const char* const kTimerDurationUuid = "70a67ebe-6c6c-4be1-9140-d23b1d594977";
const char* const kTimerEnabledUuid  = "b2140ba6-7ad1-43b9-a0a5-30b8dcda1a2e";
const char* const kProgramUuid       = "0a9c9618-4645-4dc7-8ceb-fdf228f3a8e4";
const char* const kCommandUuid       = "137371dc-8158-4ef0-a5e7-efb9f0619207";
const char* const kLiveUuid          = "457574b4-3203-4f38-93b9-43520db40d63";
const char* const kEventUuid         = "6eacd392-c722-4146-abd6-a616f98faec0";

// Characteristic ids used in Event notifications (spec section 6).
enum : uint8_t
{
  kChrNone = 0,
  kChrTarget = 1,
  kChrMode = 2,
  kChrHeatHyst = 3,
  kChrTimerDuration = 4,
  kChrTimerEnabled = 5,
  kChrProgram = 6,
  kChrCommand = 7,
  kChrCoolHyst = 8,
  kChrCount = 9
};

// Setting characteristics (readable and writable, served from s_snap): ids 1-6 and 8.
// The Command (id 7) is write-only and has no snapshot.
bool isSettingId(uint8_t id)
{
  return id >= kChrTarget && id < kChrCount && id != kChrCommand;
}

// Event result codes (spec section 9).
enum : uint8_t
{
  kResOk = 0,
  kResOutOfRange = 1,
  kResInvalid = 2,
  kResBadLength = 3,
  kResBadValue = 4,
  kResNotBonded = 5,
  kResRateLimited = 6,
  kResBusy = 7,
  kResNoProgram = 8,
  kResDropped = 9
};

// Command codes (spec section 8).
enum : uint8_t
{
  kCmdStart = 1,
  kCmdStop = 2,
  kCmdReset = 3,
  kCmdStartProgram = 4,
  kCmdClearProgram = 5
};

constexpr size_t kProgramStepBytes = 6;
constexpr size_t kProgramMaxLen = 1 + kProgramStepBytes * CONFIG_PROGRAM_MAX_STEPS;
static_assert(CONFIG_PROGRAM_MAX_STEPS == 10,
              "docs/ble_spec.md Program layout allows at most 10 steps (61 bytes): change the spec first");
constexpr size_t kWriteMaxLen = 64;   // largest write copied into the queue; longer => BAD_LENGTH
static_assert(kProgramMaxLen <= kWriteMaxLen, "write queue entry too small for the Program characteristic");
constexpr size_t kLiveLen = 20;   // docs/ble_spec.md section 10 (offsets 16/18 = sensor 1/2, decision 67)
// Live must fit one notification at the default ATT MTU (23 - 3 bytes header = 20), so a phone
// that never negotiates a larger MTU still receives the whole value.
static_assert(kLiveLen <= 20, "Live must fit one notification at the default ATT MTU (20 bytes)");
constexpr size_t kEventLen = 5;
constexpr int16_t kTempInvalid = 0x7FFF;

// ---- Policy constants (spec sections 4, 11, 13) ---------------------------------------------

constexpr uint8_t kWriteQueueLen = 16;
constexpr uint8_t kEventQueueLen = 16;
constexpr uint8_t kEventsPerPass = 2;
constexpr unsigned long kRateIntervalMs = 250;        // 4 writes/s
constexpr uint8_t kRateBurst = 8;
constexpr unsigned long kRateEventIntervalMs = 1000;  // at most one RATE_LIMITED Event per second
constexpr unsigned long kChangeEventIntervalMs = 250; // local change Events coalesced per setting
constexpr unsigned long kLiveBuildMs = 250;
constexpr unsigned long kLiveMinNotifyMs = 1000;
constexpr unsigned long kPasskeyShowMs = 60000;
constexpr unsigned long kAdvCheckMs = 2000;
constexpr uint8_t kRequiredKeySize = 16;
constexpr uint16_t kNoConn = BLE_HS_CONN_HANDLE_NONE;

// Write queue entry flags.
constexpr uint8_t kWfLinkOk = 0x01;   // encrypted + authenticated + bonded + 16-byte key at write time
constexpr uint8_t kWfTooLong = 0x02;  // written value longer than kWriteMaxLen (data not copied)

struct WriteEntry
{
  uint8_t id;
  uint8_t flags;
  uint8_t len;
  uint8_t data[kWriteMaxLen];
};

struct EventEntry
{
  uint8_t id;
  uint8_t result;
  uint8_t source;
  uint8_t detail;
};

struct Snapshot   // canonical (stored) value of a setting characteristic, served on every read
{
  bool valid;
  uint8_t len;
  uint8_t bytes[kWriteMaxLen];
};

// ---- Shared between the BLE task and the loop task ------------------------------------------

portMUX_TYPE s_queueMux = portMUX_INITIALIZER_UNLOCKED;
WriteEntry s_queue[kWriteQueueLen];   // guarded by s_queueMux
uint8_t s_queueHead = 0;              // guarded by s_queueMux
uint8_t s_queueCount = 0;             // guarded by s_queueMux

std::atomic<uint32_t> s_droppedCount{0};
std::atomic<uint8_t> s_droppedId{kChrNone};
std::atomic<bool> s_stopOverflow{false};

std::atomic<uint16_t> s_connHandle{kNoConn};
std::atomic<uint16_t> s_extraConnHandle{kNoConn};
std::atomic<uint32_t> s_connectCount{0};
std::atomic<bool> s_linkEncrypted{false};
std::atomic<bool> s_linkAuthenticated{false};
std::atomic<bool> s_linkBonded{false};

std::atomic<bool> s_passkeyActive{false};
std::atomic<uint32_t> s_passkeyValue{0};
std::atomic<uint32_t> s_passkeyAtMs{0};

// Written only by the loop task (refreshValues) inside s_snapMux; read by onRead (BLE task) inside
// s_snapMux. The loop task reads it without the lock (it is the only writer).
portMUX_TYPE s_snapMux = portMUX_INITIALIZER_UNLOCKED;
Snapshot s_snap[kChrCount];

// Written only in bleServiceInit() before advertising starts; read-only afterwards.
BLEServer* s_server = nullptr;
BLECharacteristic* s_chr[kChrCount] = {};
BLECharacteristic* s_live = nullptr;
BLECharacteristic* s_event = nullptr;

// ---- Loop task only -------------------------------------------------------------------------

bool s_ready = false;
bool s_inCommand = false;   // a BLE command is changing settings (RESET / CLEAR PROGRAM)

bool s_dirty[kChrCount];

EventEntry s_events[kEventQueueLen];
uint8_t s_eventHead = 0;
uint8_t s_eventCount = 0;
uint8_t s_eventSeq = 0;

bool s_changePending[kChrCount];
uint8_t s_changeSource[kChrCount];
unsigned long s_lastChangeFlushMs = 0;

uint8_t s_tokens = kRateBurst;
unsigned long s_lastRefillMs = 0;
uint32_t s_rateLimitedCount = 0;
uint8_t s_rateLimitedId = kChrNone;
unsigned long s_lastRateEventMs = 0;
uint32_t s_seenConnectCount = 0;

uint8_t s_liveValue[kLiveLen];
bool s_liveSet = false;
uint8_t s_liveNotified[kLiveLen];
bool s_liveNotifiedValid = false;
unsigned long s_liveLastBuildMs = 0;
unsigned long s_liveLastNotifyMs = 0;

bool s_printedConnected = false;
bool s_printedSecure = false;
bool s_printedPasskey = false;
unsigned long s_lastAdvCheckMs = 0;
bool s_advMissing = false;

// ---- Little-endian helpers ------------------------------------------------------------------

void put16(uint8_t* p, uint16_t v)
{
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)(v >> 8);
}

void put32(uint8_t* p, uint32_t v)
{
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)(v >> 24);
}

uint16_t get16(const uint8_t* p)
{
  return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

uint32_t get32(const uint8_t* p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// =============================================================================================
// BLE task side (callbacks). Only queue copies, atomics and serving reads from s_snap.
// =============================================================================================

uint8_t idForChr(const BLECharacteristic* c)
{
  for (uint8_t i = kChrTarget; i < kChrCount; i++)
  {
    if (s_chr[i] == c)
    {
      return i;
    }
  }
  return kChrNone;
}

void queueWrite(BLECharacteristic* c, const ble_gap_conn_desc* desc)
{
  uint8_t id = idForChr(c);
  if (id == kChrNone)
  {
    return;
  }

  // Only the primary connection may change anything. A write from a second connection (which the
  // loop is about to disconnect) is ignored: not queued, no Event.
  if (desc == nullptr || desc->conn_handle != s_connHandle.load())
  {
    return;
  }

  WriteEntry e;
  e.id = id;
  e.flags = 0;
  e.len = 0;
  if (desc->sec_state.encrypted && desc->sec_state.authenticated && desc->sec_state.bonded &&
      desc->sec_state.key_size >= kRequiredKeySize)
  {
    e.flags |= kWfLinkOk;
  }

  // No lock: the library stored the written bytes with setValue() in this same task just before
  // calling onWrite (BLECharacteristic.cpp:978 -> :997), and nothing else changes the value of a
  // writable characteristic outside this task (see the threading model at the top). So this copy is
  // always the phone's bytes and always succeeds; a STOP is always recognized.
  size_t len = c->getLength();
  if (len > kWriteMaxLen)
  {
    e.flags |= kWfTooLong;
  }
  else
  {
    e.len = (uint8_t)len;
    if (len > 0)
    {
      memcpy(e.data, c->getData(), len);
    }
  }

  bool isStop = (e.flags & kWfLinkOk) && !(e.flags & kWfTooLong) && id == kChrCommand && e.len == 1 &&
                e.data[0] == kCmdStop;

  bool pushed = false;
  portENTER_CRITICAL(&s_queueMux);
  if (s_queueCount < kWriteQueueLen)
  {
    s_queue[(s_queueHead + s_queueCount) % kWriteQueueLen] = e;
    s_queueCount++;
    pushed = true;
  }
  portEXIT_CRITICAL(&s_queueMux);

  if (!pushed)
  {
    if (isStop)
    {
      s_stopOverflow.store(true);   // a STOP is never lost: executed by the loop after the queue
    }
    else
    {
      s_droppedId.store(id);
      s_droppedCount.fetch_add(1);
    }
  }
}

// Serves a read of a setting characteristic from the canonical snapshot.
// The library calls onRead before it copies the value into the read response
// (BLECharacteristic.cpp:946 onRead, then :950 os_mbuf_append of m_value), so the setValue() here is
// what this read returns. Per the library comment (:941-942) onRead is skipped for the follow-up
// requests of a long read; those return the value set by the first part.
void serveRead(BLECharacteristic* c)
{
  uint8_t id = idForChr(c);
  if (!isSettingId(id))
  {
    return;
  }
  uint8_t buf[kWriteMaxLen];
  uint8_t len = 0;
  bool valid = false;
  portENTER_CRITICAL(&s_snapMux);
  if (s_snap[id].valid)
  {
    valid = true;
    len = s_snap[id].len;
    memcpy(buf, s_snap[id].bytes, len);
  }
  portEXIT_CRITICAL(&s_snapMux);
  if (valid)
  {
    c->setValue(buf, len);   // outside the critical section (setValue takes a semaphore)
  }
}

class ValueCallbacks : public BLECharacteristicCallbacks
{
public:
  using BLECharacteristicCallbacks::onRead;
  using BLECharacteristicCallbacks::onWrite;

  void onRead(BLECharacteristic* pCharacteristic, ble_gap_conn_desc* desc) override
  {
    (void)desc;
    serveRead(pCharacteristic);
  }

  void onWrite(BLECharacteristic* pCharacteristic, ble_gap_conn_desc* desc) override
  {
    queueWrite(pCharacteristic, desc);
  }
};

class ServerCallbacks : public BLEServerCallbacks
{
public:
  using BLEServerCallbacks::onConnect;
  using BLEServerCallbacks::onDisconnect;

  void onConnect(BLEServer* pServer, ble_gap_conn_desc* desc) override
  {
    (void)pServer;
    if (desc == nullptr)
    {
      return;
    }
    uint16_t expected = kNoConn;
    if (s_connHandle.compare_exchange_strong(expected, desc->conn_handle))
    {
      s_linkEncrypted.store(false);
      s_linkAuthenticated.store(false);
      s_linkBonded.store(false);
      s_passkeyActive.store(false);
      s_connectCount.fetch_add(1);
    }
    else
    {
      s_extraConnHandle.store(desc->conn_handle);   // one connection only: the loop disconnects it
    }
  }

  void onDisconnect(BLEServer* pServer, ble_gap_conn_desc* desc) override
  {
    (void)pServer;
    if (desc == nullptr)
    {
      return;
    }
    if (desc->conn_handle == s_connHandle.load())
    {
      s_linkEncrypted.store(false);
      s_linkAuthenticated.store(false);
      s_linkBonded.store(false);
      s_passkeyActive.store(false);
      s_connHandle.store(kNoConn);
    }
    else
    {
      // A refused second connection is gone: forget its handle so the loop never disconnects a
      // reused handle. onPassKeyNotify() carries no connection handle, so the passkey may belong to
      // this connection: hide it (hiding never weakens security; a pairing primary phone simply
      // retries and gets a new passkey).
      uint16_t h = desc->conn_handle;
      s_extraConnHandle.compare_exchange_strong(h, kNoConn);
      s_passkeyActive.store(false);
    }
  }
};

// Every method overridden: nothing is accepted by default and nothing is printed.
class SecurityCallbacks : public BLESecurityCallbacks
{
public:
  // Only for a device with keyboard input (we are DisplayOnly). Return an unknown random value so a
  // pairing that reaches this path fails.
  uint32_t onPassKeyRequest() override
  {
    return esp_random() % 1000000UL;
  }

  // The passkey to show on the screen for this pairing attempt (regenerated per attempt).
  void onPassKeyNotify(uint32_t pass_key) override
  {
    s_passkeyValue.store(pass_key);
    s_passkeyAtMs.store((uint32_t)millis());
    s_passkeyActive.store(true);
  }

  bool onSecurityRequest() override
  {
    return false;
  }

  // Numeric comparison is not used (DisplayOnly): never confirm.
  bool onConfirmPIN(uint32_t pin) override
  {
    (void)pin;
    return false;
  }

  // No characteristic uses authorization flags: never authorize.
  bool onAuthorizationRequest(uint16_t connHandle, uint16_t attrHandle, bool isRead) override
  {
    (void)connHandle;
    (void)attrHandle;
    (void)isRead;
    return false;
  }

  // Called on every encryption change (pairing success or failure, bonded re-encryption).
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override
  {
    s_passkeyActive.store(false);
    if (desc == nullptr || desc->conn_handle != s_connHandle.load())
    {
      return;
    }
    s_linkEncrypted.store(desc->sec_state.encrypted != 0);
    s_linkAuthenticated.store(desc->sec_state.authenticated != 0);
    s_linkBonded.store(desc->sec_state.bonded != 0 && desc->sec_state.key_size >= kRequiredKeySize);
  }
};

ValueCallbacks s_valueCallbacks;
ServerCallbacks s_serverCallbacks;
SecurityCallbacks s_securityCallbacks;

// =============================================================================================
// Loop task side.
// =============================================================================================

bool linkReady()
{
  return s_ready && s_connHandle.load() != kNoConn && s_linkEncrypted.load() && s_linkAuthenticated.load();
}

// Loop task: only for Live / Event (not writable, so only this task changes their value), and for
// the writable characteristics only inside bleServiceInit() before advertising starts.
bool setCharValue(BLECharacteristic* c, const uint8_t* data, size_t len)
{
  if (c == nullptr)
  {
    return false;
  }
  c->setValue(data, len);
  return true;
}

void pushEvent(uint8_t id, uint8_t result, uint8_t source, uint8_t detail)
{
  if (!linkReady() || s_eventCount >= kEventQueueLen)
  {
    return;   // not stored without a phone; when full, newer Events are dropped
  }
  EventEntry& ev = s_events[(s_eventHead + s_eventCount) % kEventQueueLen];
  ev.id = id;
  ev.result = result;
  ev.source = source;
  ev.detail = detail;
  s_eventCount++;
}

void sendEvents()
{
  if (!linkReady())
  {
    s_eventCount = 0;
    return;
  }
  for (uint8_t n = 0; n < kEventsPerPass && s_eventCount > 0; n++)
  {
    const EventEntry& ev = s_events[s_eventHead];
    uint8_t b[kEventLen] = {ev.id, ev.result, ev.source, ev.detail, s_eventSeq};
    if (!setCharValue(s_event, b, kEventLen))
    {
      return;   // retry next pass
    }
    s_event->notify();
    s_eventSeq++;
    s_eventHead = (uint8_t)((s_eventHead + 1) % kEventQueueLen);
    s_eventCount--;
  }
}

uint8_t idForKey(ConfigKey key)
{
  switch (key)
  {
  case CONFIG_KEY_TARGET: return kChrTarget;
  case CONFIG_KEY_MODE: return kChrMode;
  case CONFIG_KEY_HYST_HEAT: return kChrHeatHyst;
  case CONFIG_KEY_HYST_COOL: return kChrCoolHyst;
  case CONFIG_KEY_TIMER_DURATION: return kChrTimerDuration;
  case CONFIG_KEY_TIMER_ENABLED: return kChrTimerEnabled;
  case CONFIG_KEY_PROGRAM: return kChrProgram;
  default: return kChrNone;
  }
}

// The single config_store change callback (loop task context; never calls a config setter).
void onConfigChange(ConfigKey key, ConfigSource src)
{
  uint8_t id = idForKey(key);
  if (id == kChrNone)
  {
    return;
  }
  s_dirty[id] = true;   // refresh the characteristic value in this pass
  if (s_inCommand)
  {
    pushEvent(id, kResOk, (uint8_t)src, 0);   // before the command result
  }
  else if (src != CONFIG_SRC_BLE)
  {
    s_changePending[id] = true;   // coalesced (buttons can repeat fast)
    s_changeSource[id] = (uint8_t)src;
  }
  // src == CONFIG_SRC_BLE outside a command: echo of our own write, reported by the write result.
}

void flushChangeEvents(unsigned long now)
{
  if (now - s_lastChangeFlushMs < kChangeEventIntervalMs)
  {
    return;
  }
  s_lastChangeFlushMs = now;
  for (uint8_t id = kChrTarget; id < kChrCount; id++)
  {
    if (isSettingId(id) && s_changePending[id])
    {
      s_changePending[id] = false;
      pushEvent(id, kResOk, s_changeSource[id], 0);
    }
  }
}

size_t encodeSetting(uint8_t id, uint8_t* buf)
{
  switch (id)
  {
  case kChrTarget:
    put16(buf, (uint16_t)(int16_t)lroundf(configGetTargetTemp() * 10.0f));
    return 2;
  case kChrMode:
    buf[0] = configGetIsHot() ? 0 : 1;
    return 1;
  case kChrHeatHyst:
    put16(buf, (uint16_t)lroundf(configGetHeatHysteresisC() * 10.0f));
    return 2;
  case kChrCoolHyst:
    put16(buf, (uint16_t)lroundf(configGetCoolHysteresisC() * 10.0f));
    return 2;
  case kChrTimerDuration:
    put32(buf, configGetTimerDurationS());
    return 4;
  case kChrTimerEnabled:
    buf[0] = configGetTimerEnabled() ? 1 : 0;
    return 1;
  case kChrProgram:
  {
    ProgramStep steps[CONFIG_PROGRAM_MAX_STEPS];
    uint8_t n = configGetProgram(steps, CONFIG_PROGRAM_MAX_STEPS);
    if (n > CONFIG_PROGRAM_MAX_STEPS)
    {
      n = CONFIG_PROGRAM_MAX_STEPS;
    }
    buf[0] = n;
    for (uint8_t i = 0; i < n; i++)
    {
      put16(&buf[1 + kProgramStepBytes * i], (uint16_t)steps[i].targetDeciC);
      put32(&buf[3 + kProgramStepBytes * i], steps[i].holdS);
    }
    return 1 + kProgramStepBytes * n;
  }
  default:
    return 0;
  }
}

// Updates the canonical snapshot of each changed setting. Reads are served from it in onRead
// (BLE task); the loop never calls setValue() on a writable characteristic after init.
void refreshValues()
{
  for (uint8_t id = kChrTarget; id < kChrCount; id++)
  {
    if (!isSettingId(id) || !s_dirty[id])
    {
      continue;
    }
    uint8_t buf[kWriteMaxLen];
    size_t len = encodeSetting(id, buf);
    Snapshot& sn = s_snap[id];
    if (!sn.valid || sn.len != len || memcmp(sn.bytes, buf, len) != 0)
    {
      portENTER_CRITICAL(&s_snapMux);
      memcpy(sn.bytes, buf, len);
      sn.len = (uint8_t)len;
      sn.valid = true;
      portEXIT_CRITICAL(&s_snapMux);
    }
    s_dirty[id] = false;
  }
}

uint8_t mapConfig(ConfigStatus st)
{
  switch (st)
  {
  case CONFIG_OK: return kResOk;
  case CONFIG_OUT_OF_RANGE: return kResOutOfRange;
  default: return kResInvalid;
  }
}

uint8_t mapCooking(CookingResult r)
{
  switch (r)
  {
  case COOKING_OK: return kResOk;
  case COOKING_BUSY: return kResBusy;
  case COOKING_NO_PROGRAM: return kResNoProgram;
  default: return kResInvalid;
  }
}

bool takeToken(unsigned long now)
{
  while (s_tokens < kRateBurst && now - s_lastRefillMs >= kRateIntervalMs)
  {
    s_tokens++;
    s_lastRefillMs += kRateIntervalMs;
  }
  if (s_tokens >= kRateBurst)
  {
    s_lastRefillMs = now;
  }
  if (s_tokens == 0)
  {
    return false;
  }
  s_tokens--;
  return true;
}

void reportRateLimited(unsigned long now, bool force)
{
  if (s_rateLimitedCount == 0)
  {
    return;
  }
  if (!force && now - s_lastRateEventMs < kRateEventIntervalMs)
  {
    return;
  }
  uint8_t count = (s_rateLimitedCount > 255) ? 255 : (uint8_t)s_rateLimitedCount;
  pushEvent(s_rateLimitedId, kResRateLimited, CONFIG_SRC_BLE, count);
  Serial.printf("BLE: %lu write(s) rate-limited\n", (unsigned long)s_rateLimitedCount);
  s_rateLimitedCount = 0;
  s_lastRateEventMs = now;
}

uint8_t runCommand(uint8_t code)
{
  switch (code)
  {
  case kCmdStart:
    return mapCooking(cookingStartManual());
  case kCmdStop:
    cookingStop();
    return kResOk;
  case kCmdReset:
    if (cookingIsActive())
    {
      return kResBusy;
    }
    s_inCommand = true;
    configResetDefaults(CONFIG_SRC_BLE);
    s_inCommand = false;
    return kResOk;
  case kCmdStartProgram:
    return mapCooking(cookingStartProgram());
  case kCmdClearProgram:
    s_inCommand = true;
    configClearProgram(CONFIG_SRC_BLE);
    s_inCommand = false;
    return kResOk;
  default:
    return kResBadValue;
  }
}

// Wire-format check (length / type only) and the config_store setter. Returns the Event result.
uint8_t applyWrite(const WriteEntry& e)
{
  const uint8_t* d = e.data;
  switch (e.id)
  {
  case kChrTarget:
    if (e.len != 2) return kResBadLength;
    return mapConfig(configSetTargetTemp((int16_t)get16(d) / 10.0f, CONFIG_SRC_BLE));
  case kChrMode:
    if (e.len != 1) return kResBadLength;
    if (d[0] > 1) return kResBadValue;
    return mapConfig(configSetIsHot(d[0] == 0, CONFIG_SRC_BLE));
  case kChrHeatHyst:
    if (e.len != 2) return kResBadLength;
    return mapConfig(configSetHeatHysteresisC(get16(d) / 10.0f, CONFIG_SRC_BLE));
  case kChrCoolHyst:
    if (e.len != 2) return kResBadLength;
    return mapConfig(configSetCoolHysteresisC(get16(d) / 10.0f, CONFIG_SRC_BLE));
  case kChrTimerDuration:
    // Decision 53 N4 (remaining time while cooking) is handled by control-logic in timer.*.
    if (e.len != 4) return kResBadLength;
    return mapConfig(configSetTimerDurationS(get32(d), CONFIG_SRC_BLE));
  case kChrTimerEnabled:
    if (e.len != 1) return kResBadLength;
    if (d[0] > 1) return kResBadValue;
    return mapConfig(configSetTimerEnabled(d[0] == 1, CONFIG_SRC_BLE));
  case kChrProgram:
  {
    if (e.len < 1 || e.len > kProgramMaxLen || (size_t)e.len != 1 + kProgramStepBytes * (size_t)d[0])
    {
      return kResBadLength;
    }
    ProgramStep steps[CONFIG_PROGRAM_MAX_STEPS];
    uint8_t n = d[0];
    for (uint8_t i = 0; i < n; i++)
    {
      steps[i].targetDeciC = (int16_t)get16(&d[1 + kProgramStepBytes * i]);
      steps[i].holdS = get32(&d[3 + kProgramStepBytes * i]);
    }
    return mapConfig(configSetProgram(steps, n, CONFIG_SRC_BLE));
  }
  case kChrCommand:
    if (e.len != 1) return kResBadLength;
    return runCommand(d[0]);
  default:
    return kResInvalid;
  }
}

const char* chrName(uint8_t id)
{
  switch (id)
  {
  case kChrTarget: return "target";
  case kChrMode: return "mode";
  case kChrHeatHyst: return "heat hysteresis";
  case kChrCoolHyst: return "cool hysteresis";
  case kChrTimerDuration: return "timer duration";
  case kChrTimerEnabled: return "timer enabled";
  case kChrProgram: return "program";
  case kChrCommand: return "command";
  default: return "?";
  }
}

void processWrite(const WriteEntry& e, unsigned long now)
{
  bool tooLong = (e.flags & kWfTooLong) != 0;
  bool isStop = !tooLong && e.id == kChrCommand && e.len == 1 && e.data[0] == kCmdStop;
  uint8_t detail = (e.id == kChrCommand && e.len == 1) ? e.data[0] : 0;

  // The raw written bytes stay in the characteristic, but every read is served from the canonical
  // snapshot (onRead), so a read never returns a rejected or non-canonical value.

  if (!isStop && !takeToken(now))
  {
    s_rateLimitedCount++;
    s_rateLimitedId = e.id;
    reportRateLimited(now, false);
    return;
  }

  uint8_t result;
  if (!(e.flags & kWfLinkOk))
  {
    result = kResNotBonded;
  }
  else if (tooLong)
  {
    result = kResBadLength;
  }
  else
  {
    result = applyWrite(e);
  }

  pushEvent(e.id, result, CONFIG_SRC_BLE, detail);
  if (e.id == kChrCommand)
  {
    Serial.printf("BLE: command %u -> result %u\n", (unsigned)detail, (unsigned)result);
  }
  else
  {
    Serial.printf("BLE: write %s -> result %u\n", chrName(e.id), (unsigned)result);
  }
}

void drainWrites(unsigned long now)
{
  for (uint8_t n = 0; n < kWriteQueueLen; n++)
  {
    WriteEntry e;
    bool got = false;
    portENTER_CRITICAL(&s_queueMux);
    if (s_queueCount > 0)
    {
      e = s_queue[s_queueHead];
      s_queueHead = (uint8_t)((s_queueHead + 1) % kWriteQueueLen);
      s_queueCount--;
      got = true;
    }
    portEXIT_CRITICAL(&s_queueMux);
    if (!got)
    {
      break;
    }
    processWrite(e, now);
  }

  // A STOP that did not fit into the queue: executed after the queued writes (it was written last).
  if (s_stopOverflow.exchange(false))
  {
    cookingStop();
    pushEvent(kChrCommand, kResOk, CONFIG_SRC_BLE, kCmdStop);
    Serial.println("BLE: command 2 (queue overflow) -> result 0");
  }

  uint32_t dropped = s_droppedCount.exchange(0);
  if (dropped > 0)
  {
    pushEvent(s_droppedId.load(), kResDropped, CONFIG_SRC_BLE, (dropped > 255) ? 255 : (uint8_t)dropped);
    Serial.printf("BLE: %lu write(s) dropped (queue full)\n", (unsigned long)dropped);
  }
}

// Live temperature encoding (spec section 3): int16 in 0.1 °C, 0x7FFF for NAN / out of int16 range.
int16_t encodeLiveTemp(float t)
{
  if (!isnan(t) && t > -3000.0f && t < 3000.0f)
  {
    return (int16_t)lroundf(t * 10.0f);
  }
  return kTempInvalid;
}

void updateLive(unsigned long now)
{
  if (s_liveSet && now - s_liveLastBuildMs < kLiveBuildMs)
  {
    return;
  }
  s_liveLastBuildMs = now;

  uint8_t b[kLiveLen];
  memset(b, 0, sizeof(b));
  put16(&b[0], (uint16_t)encodeLiveTemp(sensorsGetCurrentTemp()));
  put16(&b[2], safetyGetStatusBits());
  int rem = timerGetRemainingSeconds();
  put32(&b[4], rem < 0 ? 0u : (uint32_t)rem);
  b[8] = programGetStepIndex();
  b[9] = programGetStepCount();
  b[10] = programIsHolding() ? 0x01 : 0x00;
  b[11] = 0;
  put32(&b[12], programGetStepRemainingS());
  put16(&b[16], (uint16_t)encodeLiveTemp(sensorsGetSensorTemp(0)));   // sensor 1
  put16(&b[18], (uint16_t)encodeLiveTemp(sensorsGetSensorTemp(1)));   // sensor 2

  if (!s_liveSet || memcmp(b, s_liveValue, kLiveLen) != 0)
  {
    if (setCharValue(s_live, b, kLiveLen))
    {
      memcpy(s_liveValue, b, kLiveLen);
      s_liveSet = true;
    }
  }

  if (linkReady() && s_liveSet && (!s_liveNotifiedValid || memcmp(s_liveValue, s_liveNotified, kLiveLen) != 0) &&
      now - s_liveLastNotifyMs >= kLiveMinNotifyMs)
  {
    s_live->notify();
    memcpy(s_liveNotified, s_liveValue, kLiveLen);
    s_liveNotifiedValid = true;
    s_liveLastNotifyMs = now;
  }
}

void housekeeping(unsigned long now)
{
  // A second connection (should not happen: advertising stops on connect) is closed.
  uint16_t extra = s_extraConnHandle.exchange(kNoConn);
  if (extra != kNoConn && extra != s_connHandle.load() && s_server != nullptr)
  {
    s_server->disconnect(extra);
    Serial.println("BLE: second connection refused");
  }

  // New connection: full rate-limit bucket, fresh Live notification state.
  uint32_t cc = s_connectCount.load();
  if (cc != s_seenConnectCount)
  {
    s_seenConnectCount = cc;
    s_tokens = kRateBurst;
    s_lastRefillMs = now;
    s_rateLimitedCount = 0;
    s_liveNotifiedValid = false;
    s_eventCount = 0;
  }

  bool connected = bleServiceIsConnected();
  if (connected != s_printedConnected)
  {
    s_printedConnected = connected;
    Serial.println(connected ? "BLE: connected" : "BLE: disconnected");
    if (!connected)
    {
      s_eventCount = 0;
    }
  }

  bool secure = bleServiceIsBonded();
  if (secure != s_printedSecure)
  {
    s_printedSecure = secure;
    if (secure)
    {
      Serial.println("BLE: secure bonded link");
    }
  }

  bool showing = bleServiceGetPairingPasskey(nullptr);
  if (showing != s_printedPasskey)
  {
    s_printedPasskey = showing;
    Serial.println(showing ? "BLE: pairing, passkey shown on screen" : "BLE: passkey hidden");
  }

  // Self-heal: advertising must run whenever no phone is connected. The library restarts it on
  // disconnect; restart it here only if it stayed off for a whole check period.
  if (now - s_lastAdvCheckMs >= kAdvCheckMs)
  {
    s_lastAdvCheckMs = now;
    bool advertising = BLEDevice::getAdvertising()->isAdvertising();
    if (!connected && !advertising)
    {
      if (s_advMissing)
      {
        BLEDevice::startAdvertising();
        Serial.println("BLE: advertising restarted");
        s_advMissing = false;
      }
      else
      {
        s_advMissing = true;
      }
    }
    else
    {
      s_advMissing = false;
    }
  }
}

}  // namespace

// =============================================================================================
// Public interface
// =============================================================================================

void bleServiceInit()
{
  for (uint8_t i = 0; i < kChrCount; i++)
  {
    s_snap[i].valid = false;
    s_snap[i].len = 0;
    s_dirty[i] = true;
    s_changePending[i] = false;
    s_changeSource[i] = 0;
  }

  char name[16];
  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_BT) == ESP_OK)
  {
    snprintf(name, sizeof(name), "BrewCtl-%02X%02X", mac[4], mac[5]);
  }
  else
  {
    snprintf(name, sizeof(name), "BrewCtl");
  }

  if (!BLEDevice::init(String(name)))
  {
    Serial.println("BLE: start failed (init), BLE off");
    return;
  }

  // Security (spec section 4): LE Secure Connections, MITM, bonding, DisplayOnly, new random
  // passkey per pairing attempt, security request right after connect.
  BLEDevice::setSecurityCallbacks(&s_securityCallbacks);
  BLESecurity::setCapability(ESP_IO_CAP_OUT);
  BLESecurity::setAuthenticationMode(true, true, true);
  BLESecurity::setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  BLESecurity::setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  BLESecurity::setPassKey(false);
  BLESecurity::regenPassKeyOnConnect(true);
  BLESecurity::setForceAuthentication(true);

  s_server = BLEDevice::createServer();
  if (s_server == nullptr)
  {
    Serial.println("BLE: start failed (server), BLE off");
    return;
  }
  s_server->setCallbacks(&s_serverCallbacks);
  s_server->advertiseOnDisconnect(true);

  BLEService* svc = s_server->createService(kServiceUuid);
  if (svc == nullptr)
  {
    Serial.println("BLE: start failed (service), BLE off");
    return;
  }

  const uint32_t kRead = BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_READ_ENC |
                         BLECharacteristic::PROPERTY_READ_AUTHEN;
  const uint32_t kWrite = BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_ENC |
                          BLECharacteristic::PROPERTY_WRITE_AUTHEN;
  const uint32_t kNotify = BLECharacteristic::PROPERTY_NOTIFY;

  s_chr[kChrTarget] = svc->createCharacteristic(kTargetUuid, kRead | kWrite);
  s_chr[kChrMode] = svc->createCharacteristic(kModeUuid, kRead | kWrite);
  s_chr[kChrHeatHyst] = svc->createCharacteristic(kHeatHystUuid, kRead | kWrite);
  s_chr[kChrTimerDuration] = svc->createCharacteristic(kTimerDurationUuid, kRead | kWrite);
  s_chr[kChrTimerEnabled] = svc->createCharacteristic(kTimerEnabledUuid, kRead | kWrite);
  s_chr[kChrProgram] = svc->createCharacteristic(kProgramUuid, kRead | kWrite);
  s_chr[kChrCommand] = svc->createCharacteristic(kCommandUuid, kWrite);
  s_live = svc->createCharacteristic(kLiveUuid, kRead | kNotify);
  s_event = svc->createCharacteristic(kEventUuid, kRead | kNotify);
  // Created last so the attribute handles of the existing characteristics stay where they were.
  s_chr[kChrCoolHyst] = svc->createCharacteristic(kCoolHystUuid, kRead | kWrite);

  for (uint8_t i = kChrTarget; i < kChrCount; i++)
  {
    if (s_chr[i] == nullptr)
    {
      Serial.println("BLE: start failed (characteristic), BLE off");
      return;
    }
    s_chr[i]->setCallbacks(&s_valueCallbacks);
  }
  if (s_live == nullptr || s_event == nullptr)
  {
    Serial.println("BLE: start failed (characteristic), BLE off");
    return;
  }

  // Initial values, set here before advertising (no connection yet). After this point the loop task
  // never calls setValue() on ids 1-8; reads of ids 1-6 and 8 are served from s_snap in onRead.
  // The Program value gets its maximum capacity first (WString move() reuses a large enough buffer,
  // so later shorter values are copied in place).
  uint8_t zero[kProgramMaxLen];
  memset(zero, 0, sizeof(zero));
  setCharValue(s_chr[kChrProgram], zero, kProgramMaxLen);
  setCharValue(s_chr[kChrCommand], zero, 1);
  uint8_t ev[kEventLen] = {0, 0, 0, 0, 0};
  setCharValue(s_event, ev, kEventLen);
  refreshValues();
  for (uint8_t id = kChrTarget; id < kChrCount; id++)
  {
    if (isSettingId(id) && s_snap[id].valid)
    {
      setCharValue(s_chr[id], s_snap[id].bytes, s_snap[id].len);
    }
  }
  updateLive(millis());

  if (!svc->start())
  {
    Serial.println("BLE: start failed (service start), BLE off");
    return;
  }

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(kServiceUuid);
  adv->setScanResponse(true);

  configSetChangeCallback(onConfigChange);
  s_ready = true;
  BLEDevice::startAdvertising();
  Serial.printf("BLE: advertising as %s\n", name);
}

void bleServiceUpdate()
{
  if (!s_ready)
  {
    return;
  }
  unsigned long now = millis();
  housekeeping(now);
  drainWrites(now);
  reportRateLimited(now, false);
  flushChangeEvents(now);
  refreshValues();
  updateLive(now);
  sendEvents();
}

bool bleServiceIsConnected()
{
  return s_ready && s_connHandle.load() != kNoConn;
}

bool bleServiceIsBonded()
{
  return bleServiceIsConnected() && s_linkEncrypted.load() && s_linkAuthenticated.load() && s_linkBonded.load();
}

bool bleServiceGetPairingPasskey(uint32_t* passkey)
{
  if (!s_ready || !s_passkeyActive.load())
  {
    return false;
  }
  if ((uint32_t)millis() - s_passkeyAtMs.load() >= kPasskeyShowMs)
  {
    return false;   // expired (the flag is cleared only by the BLE task, so a new attempt is never hidden)
  }
  if (passkey != nullptr)
  {
    *passkey = s_passkeyValue.load();
  }
  return true;
}
