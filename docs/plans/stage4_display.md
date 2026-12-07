# Stage 4 plan — display update (prepared 2026-12-06, not started)

Branch: `feat/stage4-display` (created from `develop` 6ccb788, empty). Autonomous mode (decision 39) still applies.
Merge into `develop` after build-runner exit 0 + qa-safety `APPROVED FOR COMPILE AND BENCH TEST` (decisions 40, 54).

## Tasks (owner)
1. **display-ui** — status on screen, keep the 3-column layout (`Simulation.png`) unless a change is needed:
   - BLE status icon: advertising / connected / bonded (`bleServiceIsConnected()`, `bleServiceIsBonded()`).
   - Heater state (ON/OFF) and fault text from `safetyGetStatusBits()` (sensor 1/2 fault, disagree, stale, over-temp lockout).
   - Timer finished indication (`timerIsFinished()`); program state while running (step x/N, step target as the target, holding, step remaining) from `program.h`.
   - Long durations: show h:mm:ss (or hh:mm) when the timer is >= 100 min (E5 display part; max 359999 s).
   - E8: round the current temperature (or show 0.1 °C if it fits); never truncate.
   - E1: START on short-press release, STOP on hold >= 1.2 s (decision 49) — no brief START when holding to stop.
   - E10: remove/reduce the 250 ms ADC debug print (print on change only).
   - E11: rate-limit rendering (e.g. 5 Hz) and remove per-pass `String` building.
   - G4: if the timer is switched OFF (e.g. by BLE) while TIMER_VALUE is selected, move the selection.
   - qa Stage 3 note 4: the passkey overlay must not hide faults (show a compact fault/ERR line on the overlay).
   - Button target edits during a program change only the manual target: show that clearly or block edits during a program (decide, record ASSUMED).
2. **config-store** — decision 53 deferred notes: N1 `prefs.remove(key)` before a wrong-type repair write; N2 do not report "missing" keys as fallbacks after first boot.
3. **ble-service** (docs only) — ble_spec: one line on Program long-read mixing (qa Stage 3 note 2).
4. Then: build-runner compile -> qa-safety review (ask for the verdict in the exact form `APPROVED FOR COMPILE AND BENCH TEST` + notes) -> Lead writes test_plan Stage 4 -> git-release commit + merge into develop.

## After Stage 4 (human)
- One batched upload approval for `develop` (decision 41), then bench tests: test_plan.md Stage 1, 2, 3, 4 sections (no heater).
- Human merges `develop` -> `main` after her tests.
- Before any heater: approve decision 44 safety values, appliance details (open question A1), 5V supply (A5), relay module details (A6), mains prerequisites (decision 43).
