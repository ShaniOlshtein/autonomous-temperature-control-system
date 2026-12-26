# Open questions — information still missing (human to answer)

Answered questions move to `docs/decisions.md`. The Lead keeps this file current.

## A. Stage 1 (relay + control) — updated 2026-12-06
Answered by the human (decision 42): relay module, active level HIGH (jumper H), channel 1 = heater COM/NO on GPIO10, channel 2 (GPIO11) unused; GPIO10/11 are on the header (official schematic, docs/hardware.md).
Filled with ASSUMED defaults (decisions 44-46); the human confirms them explicitly before any heater is connected:
1. **Appliance details (still open, human will send)**: power (W), current, its own thermostat, does it heat as soon as it is plugged in. Needed before the heater approval, not for bench tests.
2. **Cooling**: answered (decisions 62-65): one controlled relay on CH2 (GPIO11) for heater OR cooler, CH1 unused. Still open: why CH1 does not work for the human (faulty relay?). Input-side COM: answered by the human 2026-12-08 (COM -> board GND, the control-circuit return for CH1/CH2).
3. **Hard limits**: ASSUMED 105 °C max, 30 s min ON / 30 s min OFF (decision 44) — human approval required before a heater is connected.
4. **Ranges, sensors, timer, boot**: ASSUMED in decisions 45-46 (A5-A8).
5. **5V supply for the relay module**: recommendation in docs/hardware.md (separate 5V >= 1 A supply with common GND for the final build). Human to decide before the final build.
6. **Relay module details** (non-blocking for the no-load bench test): does the board have a flyback diode per coil, a driver transistor after the opto, a JD-VCC jumper? Add 10 kOhm pull-downs on IN1/IN2 (recommended)? Human checks the board.
7. **Thermal behavior** (°C per minute): measure later, needed for overshoot tuning.

## B. Needed for BLE (Stage 3)
12. **Security**: pairing method (proposal: LE Secure Connections with a passkey shown on the screen) and bonded-only writes.
13. **Phone**: Android, iOS or both? Test first with nRF Connect (no app), custom app later (Flutter, Web Bluetooth or native)?
14. Should the on-device buttons stay enabled while a phone is connected? (Recommended: yes.)
15. Approve `docs/ble_spec.md` (wire format; the UUIDs were generated randomly for this project).

## C. Environment and repo
20. Git: base branch, remote and pull request policy (repo `ShaniOlshtein/autonomous-temperature-control-system`).
21. Power: USB only, or battery too? (Battery uses GPIO4 monitoring and affects the backlight.)
22. Display: temperatures with decimals (0.1 °C) or whole degrees (current)?
23. Units: Celsius only?

## D. Inconsistencies between the summary document and the code
- The summary says the relay/heater logic exists; **the code has no relay and no setpoint comparison** (UI prototype only).
- The summary says the loop runs "many times per second"; sensors are read every 2 s (fine for brewing; confirm).
- README lists `currentTemp` as a configuration variable; it is a measurement.
- The ASCII flow in the summary has no fault or sensor-error branch.

## E. Current quirks kept unchanged in Stage 0 (decision 15) — decide the fix in Stage 1
Found in `cooking_temperature_control.ino` (479 lines, `main` 43e3339). For each one: keep, fix, or change.
- E1. **SW5 hold from stopped**: START fires on press, then STOP fires after 1.2 s. Holding SW5 to stop always passes through START first.
- E2. **SW5 press while already active**: redraws the whole static screen again (possible flicker) and resets the one-second timestamp, so the current second restarts.
- E3. **Timer ON while cooking is already active**: `previousMillis` is only set at START, so the first decrement can happen immediately.
- E4. **Timer reaches 0**: nothing happens. It stays at 00:00, cooking stays active, no beep or stop.
- E5. **Timer value has no upper limit** (`int remainingSeconds`); minutes above 99 show 3+ digits. The value can also be edited while counting.
- E6. **Target temperature**: only clamped at 0, no upper limit. Shown as a whole number.
- E7. **HOT/COLD (`isHot`) is cosmetic**: it changes only the label; nothing uses it.
- E8. **Temperatures are truncated, not rounded** (`(int)temp`): 64.9 shows 64; negative values truncate toward zero.
- E9. **Sensor reading by index** (`getTempCByIndex`): sensor order can change after replugging; the 85 °C power-on value of a DS18B20 is not filtered (relevant for safety in Stage 1).
- E10. **Serial output volume**: ADC debug line every 250 ms and per-sensor lines every 2 s.
- E11. **Rendering**: all three sprites are redrawn on every `loop()` pass with no rate limit, and `String` objects are built each pass (heap use).
- E12. **Boot state**: cooking inactive and timer OFF at boot; there is no saved state (ties to question 8).

## F. VS Code toolchain (plan `docs/plans/vscode_toolchain.md`) — open on 2026-11-19
- F1. Approve fix bundle A-D from the qa-safety review (settings.json rules, settings.local.json `git push *`, git-release docs-only check, wording).
- F2. Arduino IDE program-size lines for the same commit (compare with arduino-cli: 365286 bytes, 27%; globals 28360 bytes, 8%).
- F3. Keep `tools/build.ps1` without `-v` (no "Used library" table; versions from `core list`/`lib list`)? Lead recommends yes.
- F4. Is GitHub branch protection enabled on `main`?

## G. Buttons — open on 2026-11-22
- G1. SW5 does not work: human says it is a hardware fault that existed before; she will fix it. After the fix, measure its ADC value (Serial `ADC=...`) to check the SW5 range 3001-3400.
- G2. ADC values of SW1, SW2 and "no button" were never measured on this board (only SW3 1702-1705 and SW4 2789-2793 on 2026-11-22, SW4 about 2664 earlier).
- G4 (2026-11-22, Stage 2/3). If a later writer (BLE, config_store) switches the timer OFF while TIMER_VALUE is selected, the selection is hidden and SW2/SW3 still change the hidden timer value. Today impossible (the timer toggles only while TIMER_POWER is selected; display-ui preflight for decision 38). Handle when another writer of the timer enable is added.

## H. Alerts — open on 2026-12-08
- H1. (non-blocking) A fault that already alarmed and never cleared for 10 s does not alarm again on the next START (decision 66 re-arm logic kept). Should every START re-arm all fault bits so any fault present at START always sounds? control-logic recommends yes (small buzzer.cpp change). Relay safety is unaffected either way.
- H2. (cosmetic) Status bit 2 (sensor difference > 20 °C) is not aged: if reads stop, it keeps its last value while bit 8 (stale) is set.

## I. Software E-stop (decisions 69-73) — open on 2026-12-11
- I1. (non-blocking) ESP32-S3 internal pull-up value and GPIO input hysteresis from the official Espressif datasheet (not in the repo). Decides the real release-edge time constant on GPIO14 and whether a slow release can create extra FALLING edges (bench step E6b shows it in practice).
- I2. (non-blocking) GPIO14 wiring (KEY -> GPIO14, HIGH at rest / LOW pressed) ASSUMED until the human's board check E0.
