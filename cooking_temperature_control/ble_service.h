#pragma once
// BLE GATT service (Stage 3, decision 52). Owner: ble-service.
// Wire format and security: docs/ble_spec.md (the contract). Ranges and defaults: config_store.h only.
//
// Threading: every function below must be called from the Arduino loop task (setup()/loop()).
// The BLE callbacks (NimBLE host task) only copy writes into a queue, set atomic flags and serve
// setting reads from a snapshot; all
// config setters, commands, characteristic updates and notifications run in bleServiceUpdate().
// This module never touches a relay or a pin. START/STOP go through cooking.h (control-logic).
#include <stdint.h>

// Call once in setup(), after configInit() and before safetyEnableWatchdog():
// BLEDevice::init() blocks until the BLE host is synced. Registers the config change callback
// (the single slot, configSetChangeCallback). On any BLE start-up error it prints one line and BLE
// stays off; control is not affected.
void bleServiceInit();

// Call every loop() pass. Drains the write queue (applies settings with CONFIG_SRC_BLE, runs
// commands), refreshes characteristic values, sends Live / Event notifications. Never blocks.
void bleServiceUpdate();

// True while a phone is connected (any security state).
bool bleServiceIsConnected();

// True while the connected link is encrypted, authenticated (MITM) and bonded, i.e. BLE writes are accepted.
bool bleServiceIsBonded();

// True only while a pairing passkey must be shown on the screen; *passkey = 0..999998 (library
// generator), show it with 6 digits (leading zeros). Cleared when pairing completes or fails, on
// disconnect, or after 60 s. passkey may be nullptr. Never print or store the value.
bool bleServiceGetPairingPasskey(uint32_t* passkey);
