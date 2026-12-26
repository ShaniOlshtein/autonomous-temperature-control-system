# Firmware architecture (target design)

```
 BLE (phone)      display + buttons
      \                /
       +--> config_store  (settings table, range validation, NVS, last-write-wins)
                  |  validated settings (ranges checked at compile time below safety.h limits)
                  v
 sensors --> thermostat --> safety --> one controlled relay (CH2: heater OR cooler; CH1 always OFF)
 timer  -----------^
```

## Modules and owners
All module files (`.ino`, `.cpp`, `.h`) live in the sketch folder `cooking_temperature_control/`.

| Module | Owner | Responsibility | Stage |
|---|---|---|---|
| `pins.h` | hardware-pins | GPIO names | 0 |
| `sensors.*` | control-logic | DS18B20 read, average, fault detection | 0 |
| `timer.*` | control-logic | runtime state: remaining time, running | 0 |
| main `.ino` | control-logic | `setup()` / `loop()` call init/update of each module | 0 |
| `config_store.*` | config-store | thin holder in Stage 0; settings table, ranges, NVS from Stage 2 | 0 / 2 |
| `display_ui.*`, `input.*` | display-ui | screen and buttons | 0 |
| `thermostat.*`, `safety.*` | control-logic | hysteresis, relays, hard limits, watchdog | 1 |
| `ble_service.*` | ble-service | GATT, security, notifications | 3 |

## Rules
- BLE, UART, display and buttons only call `config_store` setters. Only thermostat and safety touch relays.
- The control loop keeps working without BLE. Settings are applied at the next control tick.
- Range validation: only in `config_store` setters (they return a status code). Hard limits: constants in `safety.h`; `config_store` static_asserts its ranges stay below them and never defines them; `safety.*` clamps at run time. Both layers protect independently.
- Setting vs state: the timer **duration** is a setting; the **remaining time** is runtime state in `timer.*`. Only the duration is saved to flash.
- Conflict rule: last write wins (`config_store`); local changes are notified to BLE.
- Init order in `setup()` (Stage 1): `safetyInit()` first (both relay pins preset with `gpio_set_level` to `RELAY_INACTIVE_LEVEL`, then `pinMode`), `buzzerInit()` (buzzer pin preset inactive, decision 66), Serial, `configInit()` (NVS load), `serialCmdInit()` (UART commands, decision 74), display backlight, input, sensors, display, `bleServiceInit()` (blocks while the BLE host starts; relays already OFF), and `safetyEnableWatchdog()` last.
- Loop order (Stage 3; E-stop take first since decision 72; UART commands after BLE since decision 74): E-stop, input, config (deferred NVS save), BLE (applies queued writes and commands), UART commands (`serialCmdUpdate()`), display blink, sensors, timer, program, thermostat, safety, buzzer (reads status/timer/target-reached edges, decision 66), display redraw, display render.
- START/STOP (Stage 3, `cooking.*`, owner control-logic): one path for buttons and BLE: `cookingStartManual()`, `cookingStop()`, `cookingStartProgram()`.
- Programs (Stage 2, `program.*`, owner control-logic): runs the program stored by `config_store`; the thermostat uses the step target while a program runs.
- The thermostat only returns a request (`THERMOSTAT_OFF_NOW` / `THERMOSTAT_OFF` / `THERMOSTAT_HEAT_ON` / `THERMOSTAT_COOL_ON`; safety honours an ON only if it matches the current mode (decisions 62-64)); `safety` decides and is the only module that writes relay pins. OFF_NOW (fault, lockout, stop, timer finished, COLD) is immediate; a hysteresis OFF waits for `SAFETY_MIN_ON_MS`; ON waits for `SAFETY_MIN_OFF_MS`.
- Watchdog: core task watchdog (`enableLoopWDT()`), 5 s, panic and reboot; the core feeds it before every `loop()`. If arming fails the heater stays locked OFF.
- Status bits: `safetyGetStatusBits()` (bits per `docs/ble_spec.md`, plus 8 = sensor stale, 9 = program running, 10 = program finished).
- Tasks: the Arduino loop task (priority 1) runs alone on core 1 and never blocks; it does control, BLE-queue processing and UI. The NimBLE host runs in its own task on core 0; its callbacks only queue data for the loop.
- Pins come only from `pins.h`.

## Stages
0. Split the current sketch into modules, no behavior change (`docs/stage0_refactor.md`).
1. Control with relay, hysteresis, fail-safe (no BLE).
2. `config_store` complete (table, NVS, timer duration vs remaining).
3. BLE service.
4. Display update.
5. Phone app (later, separate decision).

## Serial (USB-CDC) rule
`setup()` sets `Serial.setTxTimeoutMs(0)` (decision 37): Serial writes never block `loop()`; output may be dropped when no host reads. Do not call `Serial.flush()`: with timeout 0 it discards pending output (core 3.3.11 `HWCDC.cpp` flush). Print only from the loop task; with timeout 0 a write from a second task can be dropped when the TX lock is held.
