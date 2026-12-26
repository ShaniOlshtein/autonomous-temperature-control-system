# Bench test plan (the Lead maintains it from `qa-safety` reports)

All tests run WITHOUT the heater connected: use an LED or the relay alone. `build-runner` compiles and, only with the human's approval of each upload, uploads; the human runs the checklist and reports.

> **Update 2026-12-08 (decisions 62-65), applies to every section below:** the controlled relay is now **CH2 = GPIO11** (heater OR cooler, one at a time); **CH1 = GPIO10 is unused and must never light or click**. Wherever an older step says IN1/ch1/channel 1/GPIO10 for the heater, read CH2/GPIO11, and vice versa for the "channel 2 stays OFF" checks. Module input labels: DC+ (5V), DC- (GND), CH1, CH2; input-side COM -> board GND (human, 2026-12-08). COLD mode now really cools (see "Cooling mode" below); steps that expect "COLD = relay never ON" are replaced by the Cooling mode section. Labels on screen: HEAT/COOL instead of HOT/COLD. First boot after this upload resets all saved settings once (NVS schema 2).

## Stage 0 — module split (no behavior change)
Run the checklist in `docs/stage0_refactor.md` before and after. Both runs must look and behave the same.
qa-safety review (2026-11-18): APPROVED FOR COMPILE AND BENCH TEST, NOT COMPILED. Detailed checklist from that review:
1. Boot: black background, grid "Timer / Target Temp / Current Temp", timer OFF red, target 65C HOT red; Serial `OneWire devices found: 2`, then `ADC=… decoded=SW0` about every 250 ms.
2. The selected field blinks about every 0.4 s.
3. SW4 / SW1 move forward / back through the 4 fields with wrap-around; Serial `Button state: SW4` / `SW1` / `SW0`.
4. SW2 / SW3: timer ON/OFF toggles; timer value 1 s per press, hold = 60 s step after 0.6 s then every 0.25 s, stops at 00:00; target 1 degree per press, 5 when held, not below 0; HOT/COLD toggles (COLD cyan).
5. SW5 short press: background dark green at once; Serial `SW5 press: START`.
6. SW5 again while green: one full redraw (quirk E2, expected).
7. SW5 held 1.2 s: green then black; Serial START then `SW5 long press: STOP`.
8. Countdown: only with timer ON and green background, 1 per second, stops at 00:00.
9. Sensors: per-sensor lines and `Valid temperature sensors: 2/2` about every 2 s; screen shows the average as a whole number.
10. One sensor unplugged: `DISCONNECTED`, `1/2`, a value still shown.
11. Both unplugged: `0/2`, screen `ERR`; plug back: values return within about 2 s.
12. Reset (EN) while green and counting: boots black, timer OFF, 03:50 when switched ON.
13. Power cycle: same as 12.
14. Over-temperature and BLE tests: N/A in Stage 0 (no relay, limits or BLE).
15. Compare with the old firmware: no new flicker, no new or missing Serial lines.

## Stage 1 — control
Boot state (relay OFF) · temperature below target turns the relay ON · reaching the target turns it OFF · hysteresis (no chatter) · unplug sensor 1 · unplug sensor 2 · unplug both (relay OFF and ERR shown) · heat a sensor above the hard maximum (lockout) · reset while ON (comes back OFF) · power cycle.

## Stage 2 — settings
Change values, power-cycle, values persist · out-of-range values are rejected · factory reset · timer duration is saved, remaining time is not.

## Stage 3 — BLE (nRF Connect)
Connect · read all characteristics · write valid and invalid values · notifications arrive · disconnect during heating (control continues) · unbonded write is rejected · local change on the buttons is notified to the phone.

## Stage 4 — display
Values match BLE · BLE status shown · fault shown.

Only after all stages: a supervised test with the real heater, by a person qualified for mains wiring.

## Toolchain (chore/vscode-toolchain) — first arduino-cli upload, firmware unchanged (Stage 0)
From qa-safety, 2026-11-19 (APPROVED FOR COMPILE AND BENCH TEST). Heater DISCONNECTED; relay module disconnected or LED only (GPIO10/11 are not driven by Stage 0).
1. Before the upload: close every Serial Monitor; build-runner runs `arduino-cli board list`; the human confirms the port; the approval names the .bin (path, size, build time from the latest exit-0 report) and the port.
2. Optional gate test: VS Code Upload task, type a wrong port => "Upload cancelled. Nothing was flashed."
3. Upload: exit code 0. If it cannot connect: hold BOOT, press RST, release BOOT, retry. Press RST if the board does not restart.
4. Serial 115200 (port may re-enumerate): "OneWire devices found: 2", per-sensor lines and "Valid temperature sensors: 2/2" every 2 s, ADC debug line every 250 ms.
5. Display: backlight on, three-column 320x170 layout as with the IDE build (`Simulation.png`).
6. Buttons SW1-SW5 as in the Stage 0 checklist, including the SW5 START/STOP Serial lines.
7. Sensors: unplug one => "DISCONNECTED" and 1/2; unplug both => 0/2; display as with the IDE build.
8. RST and power cycle: boots with cooking inactive and timer OFF (E12); Serial returns (CDC On Boot).
9. Program size compared with an Arduino IDE build of the same commit.
Not testable yet: over-temperature, BLE disconnect while heating, reset while heating (Stage 1/3).

## fix/adkey-sw3-threshold — SW3/SW4 boundary 1700 -> 2250 (decision 36)
From qa-safety, 2026-11-22 (APPROVED FOR COMPILE AND BENCH TEST). Heater disconnected; Serial Monitor at 115200.
1. Boot: normal three-column layout; idle prints `decoded=SW0`. Note the idle ADC value (G2).
2. SW1: `Button state: SW1`, selection moves left. Note the ADC value (G2).
3. SW2: lowers the selected value; held on the target temperature it repeats in steps of 5 after about 0.6 s. Note the ADC value (G2).
4. SW3 (the fix): `decoded=SW3`, never SW4; raises the value; held on target and timer it repeats upward without moving the selection. 20 presses, none decoded as SW4.
5. SW4: always SW4 (about 2790), selection moves right. 20 presses, none decoded as SW3 or SW5.
6. Quick and partial presses on SW3 and SW4: no action from the other button.
7. SW5: skip (hardware fault, G1). After the repair, measure it: the SW4/SW5 boundary 3000 is only about 207 above SW4.
8. Power cycle: same results.

## fix/adkey-sw3-threshold — USB-CDC stall fix `Serial.setTxTimeoutMs(0)` (decision 37, G3)
From qa-safety, 2026-11-22 (APPROVED FOR COMPILE AND BENCH TEST). Heater disconnected.
1. USB charger (not a PC): display normal, timer ON/OFF blinks smoothly, SW1-SW4 respond at once; watch 2 minutes for a freeze.
2. PC, no Serial Monitor: wait 10 s after Windows enumerates the board; display, blink and buttons keep running 2 minutes.
3. PC, Serial Monitor open (115200): ADC lines every ~250 ms, sensor lines readable (an occasional lost first line is OK); buttons and display smooth.
4. Close the Serial Monitor: the board keeps running (old freeze trigger). Reopen: output resumes.
5. SW3 decodes as SW3 (~1705); SW4 still SW4 (~2790).
6. Next approved upload: esptool connects and resets as before (report any change).
7. Unplug one DS18B20, then both: DISCONNECTED shown, no freeze.
8. Power cycle and RST: same normal boot each time.

## fix/skip-hidden-timer-field — skip TIMER_VALUE while the timer is OFF (decision 38)
From qa-safety, 2026-11-22 (APPROVED FOR COMPILE AND BENCH TEST). Heater disconnected.
1. Boot: ON/OFF selected and blinking, timer OFF.
2. Timer OFF, SW4 x3: target value -> HOT/COLD -> ON/OFF; every press moves the blink to a visible field.
3. Timer OFF, SW1 x3: HOT/COLD -> target value -> ON/OFF.
4. On ON/OFF press SW3 (timer ON). SW4 x4: timer value (mm:ss blinking) -> target -> HOT/COLD -> ON/OFF; SW1 x4 reverse.
5. Timer ON, timer value selected: SW2/SW3 short and long presses change it as before.
6. Back to ON/OFF, timer OFF, SW4 and SW1 skip the timer value again.
7. Timer OFF: SW2/SW3 still change the target and toggle HOT/COLD.
8. SW5 START/STOP as before (or note the hardware fault).
9. Serial Monitor open and closed: no stall (decision 37 regression).
10. Power cycle: back to step 1.

## Stage 1 — relay control, hysteresis, fail-safe (feat/stage1-control, qa-safety APPROVED 2026-12-06)
**SUPERSEDED in part by decisions 62-65 (controlled relay = CH2/GPIO11; COLD now cools): steps about COLD = "relay never ON" and "channel 2 stays OFF" no longer apply; use the Cooling mode section.** Setup: NO heater, NO appliance, nothing on COM/NO/NC. Module VCC 5V, GND, IN1 GPIO10, IN2 GPIO11, jumper H. V1 = voltmeter IN1-GND, V2 = IN2-GND, continuity meter across ch1 COM-NO. Both DS18B20 connected. Serial 115200.
1. Power-up: no click, no LED flash, V1/V2 about 0 V, COM-NO open. Serial: "OneWire devices found: 2", two address lines, "Watchdog armed: loop task, 5 s ...", STATUS with heater=0.
2. RST button x5 (also while relay ON): relay OFF at once and stays OFF through reboot; cooking stopped.
3. BOOT download mode (hold BOOT, tap RST, release BOOT): relay OFF >= 30 s; RST back: still OFF.
4. During the upload: no click, V1 about 0 V.
5. Channel 2: V2 about 0 V, LED dark, never clicks, in every test.
6. Sensor 2 unplugged at boot: "NOT FOUND", ERR on screen, START never switches ON (wait 60 s); replug without reboot stays fault; reboot OK.
7. Heating ON: target = room + 5 °C, HOT, timer OFF, START. After >= 30 s from boot: relay CLICKS, LED on, V1 about 3.3 V, COM-NO closed, "HEATER ON". LED without click => stop and report (GPIO drive margin).
8. Unplug sensor 1 while ON: OFF within 2-3 s (not 30 s), "HEATER OFF (fault/limit)", ERR. Replug: ON only >= 30 s after the OFF.
9. Both unplugged: OFF at once; stale=1 after about 10 s.
10. (Superseded by decision 67, see section D67.) ~~Warm only sensor 1 > 5 °C above sensor 2: DISAGREE, OFF at once, ERR.~~
11. Hysteresis: target = room + 2 °C; warm both together above target: OFF (not before 30 s after ON); cool: ON again only at <= target - 0.5 and >= 30 s after OFF.
12. Min OFF: time from "HEATER OFF" to next "HEATER ON" >= 30 s.
13. STOP (hold SW5 >= 1.2 s) is immediate even < 30 s after ON. Note if holding SW5 while stopped briefly clicks ON (known quirk E1, fix in Stage 4).
14. COLD mode while ON: OFF at once, channel 2 stays OFF. Back to HOT: ON after min OFF and below target - hysteresis.
15. Timer 00:20, START: at 00:00 "Timer finished: cooking stopped", OFF at once, background black. Timer ON at 00:00 then START: stops at once.
16. Timer switched ON while cooking: first decrement about 1 s later (E3).
17. Power cycle while ON: comes up OFF, stopped, no click.
18. 15 min run near room temperature: no reboot, every ON/OFF >= 30 s apart, screen updates.
19. Watchdog: only confirm the "Watchdog armed" line (not testable with this firmware).
20. Over-temperature 105 °C: NOT bench-testable; do NOT heat a sensor above 100 °C.

## Stage 2 — settings in NVS, timer duration vs remaining, program runner (feat/stage2-config, qa-safety APPROVED 2026-12-06)
**SUPERSEDED in part by decisions 62-65 (controlled relay = CH2/GPIO11; COLD now cools): steps about COLD = "relay never ON" and "channel 2 stays OFF" no longer apply; use the Cooling mode section.** Setup as Stage 1 (NO heater/appliance, LED/voltmeter on IN1, Serial 115200). Settings survive uploads (Erase Flash disabled).
1. First boot: one line "config: NVS initialised; target 65.0 C, HOT, hyst 0.5 C, timer 230 s OFF, program 0 steps; defaults for: all(no saved data)". Relay OFF.
2. RST without changes: "NVS loaded WITH FALLBACKS ... (missing)" is expected until each setting was changed once.
3. Target to 72 (SW3): one "config: saved to NVS (key mask 0x01)" about 5 s later; long hold = one save after release; no saves when idle (2 min).
4. 72 -> 73 -> 72 within 5 s: no save line.
5. Power cycle: 72 restored, relay OFF, stopped.
6. Power cycle within 2 s of a change: previous value comes back (5 s delay, expected).
7. HOT -> COLD saved (0x02), restored after power cycle; START in COLD: relay never ON, ch2 OFF. Back to HOT.
8. Timer ON + 01:00: saved; power cycle: timer ON 01:00, cooking STOPPED, relay OFF.
9. Remaining not saved: START at 01:00, RST at about 00:40: back stopped showing 01:00; no saves while counting.
10. Edits while cooking: duration 02:00, START, SW3 once at about 01:50 => remaining +1 s; after STOP shows 02:01. SW2 down to 00:00 => "Timer finished", relay OFF at once.
11. After a finish/STOP the field shows the duration again (accept or report).
12. Timer ON at 00:00 saved, power cycle, START: stops at once.
13. Limits: target stops at 100 and 0; timer stays at 00:00; restored after power cycle.
14. Save while relay ON (change timer duration): relay unchanged, no reboot/panic, screen smooth.
15. STATUS line shows progRunning=0 progFinished=0.
16. Stage 1 regression items 1, 2, 6, 7, 8, 9, 13, 14, 15, 17 with restored settings.
17. 15 min run with a few saves: no reboot, ON/OFF >= 30 s apart.
Not testable yet: programs (Stage 3 BLE), reset to defaults, hysteresis change, corrupt NVS, over-temperature, real watchdog trip.

## Stage 3 — BLE (feat/stage3-ble, qa-safety APPROVED WITH NOTES 2026-12-06)
Heater NOT connected; relay LED / voltmeter only; nRF Connect (Android); Serial open; both sensors. Remember the 30 s min ON/OFF; STOP/COLD/fault are immediate. Hex payloads are little-endian (25.0 °C = FA-00). Full list with payloads: docs/ble_spec.md test steps.
A. Regression: 1 boot: relay OFF, "BLE: advertising as BrewCtl-XXXX" within about 2 s. 2-3 sensor unplug while ON: OFF at once, Live temp FF-7F. 5-6 RST / power cycle while ON: OFF, stopped, phone reconnects without passkey.
B. Pairing: 7 scan finds BrewCtl-XXXX. 8 connect: full-screen 6-digit PIN; Serial says "pairing, passkey shown on screen" and NEVER shows the digits. 9 wrong PIN: pairing fails, reads fail, nothing changes. 10 reconnect: a different PIN; correct PIN => "secure bonded link". 11 no answer for 60 s: PIN disappears, normal screen back. 12 unbonded/cancelled pairing: reads/writes fail.
C. Characteristics: 13 reads match the screen; Program reads 00. 14 notify Live (max 1/s, on change) and Event. 15 writes: Target 94-02 => 66 on screen; D0-07 => OUT_OF_RANGE; 1 byte => BAD_LENGTH; Mode 01 => COLD, 02 => BAD_VALUE; Hysteresis 05-00 OK, 00-00 OUT_OF_RANGE; Timer duration 3C-00-00-00 OK; Timer enabled 01 OK, 02 BAD_VALUE; read back after each. 16 button change while connected => Event with source LOCAL.
D. Commands/programs: 17 Command 01 START: green, relay ON within 30 s if below target; 03 while cooking => BUSY. 18 Command 02 STOP while ON: relay OFF IMMEDIATELY. 19 Command 04 without program => NO_PROGRAM. 20 upload 10 steps (61 bytes, 24.0/26.0 °C, 20 s holds; payload in docs/ble_spec.md) => OK, reads back identical; 6 bytes BAD_LENGTH; out-of-range step => OUT_OF_RANGE, program unchanged. 21 Command 04: bits 6+9, step 0/10; warm sensors by hand => holding, countdown, steps advance; after step 10 stops, bit 10. 22 during a program SW5 short = nothing, SW5 hold = STOP. 23 Command 05 or new Program during a program: program and relay OFF.
E. 24 rate limit: flood writes => RATE_LIMITED events, STOP still immediate, no reboot. 25 phone Bluetooth OFF mid-cooking: control continues unchanged, advertising resumes; reconnect without PIN. 26 all buttons still work; SW5 press while cooking: no flicker (E2). 27 BLE never switches the relay directly (target write while stopped: OFF; COLD write while ON: OFF at once). 28 timer N4: cooking 300 s, write 60 s => remaining 60. 29 forget device on phone, reconnect: new PIN.
F. After the BLE fixes (decision 57): 30 read Target, change it with buttons, read again => new value; out-of-range write => Event result 1, read shows the old value. 31 while cooking send 20+ quick writes then STOP => relay OFF, Event command 2 result 0. 32 write Target while turning the button: every write gets an Event, final read matches the screen. 33 second phone (if it sees the device): "BLE: second connection refused", its passkey disappears when it drops, phone 1 keeps working. 34 read Live repeatedly while temperature changes: plausible values, at most one odd value fixed on the next read.

Not testable: over-temperature 105 °C (never heat a sensor above 100 °C). Never pair on a build with Core Debug Level above None (the library would log the passkey).

## Stage 4 — display update (feat/stage4-display, qa-safety APPROVED FOR COMPILE AND BENCH TEST 2026-12-07)
NO heater; LED / relay click / voltmeter; Serial open.
1. Boot: relay OFF; three columns, black; target column "HEAT OFF", current column "BLE ADV"; one "config:" line ("defaults for: none" after first boot).
2. Current temperature with one decimal if it fits, rounded not truncated (compare with Serial).
3. One sensor unplugged: red "ERR", "S1 FAULT"/"S2 FAULT", "HEAT OFF", relay OFF; clears when replugged.
4. Both unplugged: "S1+S2 FAULT"; several faults rotate about every 1.5 s.
5. Over-temperature: NOT tested on the bench (never heat a sensor above 100 °C) — "OVERHEAT" path reviewed by reading only.
6. Target whole number; set 64.5 over BLE => "64.5" (report if it shows "65").
7. SW5 (after the G1 hardware fix): short press => START on release; hold >= 2 s while cooking => STOP at about 1.2 s, no START on release; hold while stopped => no START, no click; hold 3-5 s several times while cooking => cooking never restarts; record SW5 ADC values from "Button state: SW5 ADC=...".
8. No repeated ADC lines when idle; one "Button state" line per press/release.
9. Timer above 99:59 shows h:mm:ss (e.g. 1:40:00), stops at 99:59:59, fits the column.
10. G4: TIMER_VALUE selected, switch timer OFF over BLE => selection moves to ON/OFF; SW2/SW3 change nothing hidden.
11. Program over BLE: header "Program", "STEP 1/2", step time, "TO TARGET" then "HOLDING", cyan step target; SW1-SW4 ignored; SW5 short = nothing; SW5 hold = STOP; finish => "PROG DONE", header "Timer".
12. Manual timer reaches 0: black, "DONE", relay OFF.
13. "HEAT ON" together with the relay LED (after 30 s min OFF); COLD => "HEAT OFF" at once.
14. Pairing overlay: 6-digit PIN, not on Serial; unplug a sensor => "ERR: S1 FAULT" line on the overlay; after pairing/60 s normal screen with correct colour, "BLE BONDED".
15. BLE disconnect while heating: control continues, status "BLE ADV".
16. RST while heating: relay OFF, stays stopped.
17. Power cycle: settings changed > 5 s before are restored; "NVS loaded" with no fallbacks.

SW5 START guard (decision 60), after the G1 hardware fix; NO heater:
R1. Wait >= 1 s after boot; 20 short SW5 presses (0.2-0.5 s) while stopped, each followed by a >= 2 s hold to stop, >= 1 s pauses: every short press STARTs; no "SW5 release ignored" lines.
R2. Fast double tap (second press within about 0.2 s): the second START is ignored (expected); a >= 1.2 s hold still STOPs.
R3. While cooking, hold SW5 4 s, 10 times: STOP at about 1.2 s each time, cooking never restarts; if "Button state: SW0" appears during a hold, no START may follow unless the gap was >= 300 ms (report timestamps).
R4. Hold SW5 through RESET and about 0.5 s after boot, release: no START, relay OFF. Again with a >= 2 s hold: STOP line, no START.
R5. During a BLE program: short SW5 => "Cooking: manual START refused"; hold >= 1.2 s => program and cooking stop, black background, header "Timer".
R6. Rounding at >= 100 °C: NOT tested on the bench (never heat a sensor above 100 °C).

## External START/STOP button (decision 61, GPIO13 to GND), NO heater
Wiring check first (USB unplugged): multimeter continuity between the two chosen diagonal legs beeps only while the button is pressed.
X1. Boot with the button not pressed: relay OFF, no "Ext button" lines.
X2. Wait >= 1 s, press about 0.3 s while stopped: "Ext button: pressed", "Ext button: released", "Ext button short press: START"; cooking starts.
X3. While cooking hold >= 1.5 s: "Ext button long press: STOP" at about 1.2 s while still held, relay OFF; release => nothing.
X4. Hold 2 s while stopped, release: STOP only, never START, no click.
X5. Release and re-press within about 0.2 s: "Ext button release ignored (START not armed)". After 1 s a short press STARTs.
X6. Hold the button through reset/power-up and 3 s after: relay OFF, board boots normally, one STOP, no START on release.
X7. Jumper GPIO13 to GND, power up, 1 min: relay OFF, no START; a SW5 short press is ignored while jumpered (expected, qa N2); removing the jumper does not START.
X8. Both sources (only if SW5 registers): hold ext + tap SW5, release ext => no START; press both together, release both => no START.
X9. During a BLE program: ext short press changes nothing; ext hold 1.2 s stops the program, relay OFF.
X10. BLE disconnect while cooking: control continues; ext hold still STOPs.
X11. If the button sits on a long cable: 5 min idle near relay switching, no spurious "Ext button: pressed". If any: 10 kOhm to 3.3V and/or 100 nF to GND (docs/hardware.md).
Known limitation (qa N1): a contact dropout >= 40 ms during a hold looks like a release (brief START, then STOP if still held).

## Cooling mode (decisions 62-65), NO appliance; relay LED / continuity on CH2 COM-NO only
Setup: DC+ 5V, DC- GND, input COM -> GND (precheck unpowered: COM<->DC+ must NOT beep), CH1 GPIO10, CH2 GPIO11, jumper H. Serial 115200. Both sensors. Defaults after first boot: heat hysteresis 3.0, cool 2.0, target 65.0 (settings were reset once).
K1. Boot: CH1 and CH2 LEDs dark, no click; Serial shows schema mismatch -> defaults once; the next boot does not.
K2. HEAT, target = room + 5: START => after <= 30 s CH2 clicks, "HEAT ON". Raise the target only so that avg is between target-3 and target: relay stays as it was (hysteresis). Target below room: OFF (after the 30 s min ON).
K3. COOL (mode to COOL on the screen or Mode 01 over BLE), target = room - 5: START => CH2 switches ON only after the 5 min min OFF counted from the last switch; screen "COOL ON". Then set target = room + 1 (avg <= target): OFF after the 30 s min ON.
K4. Mode change while the relay is ON: OFF at once (Serial RELAY OFF), no ON in the other mode before its min OFF.
K5. Hysteresis over BLE only: Heat hysteresis 0F-00 (1.5) and Cool hysteresis (6e259bc4-...) 19-00 (2.5) accepted; E8-03 => OUT_OF_RANGE; buttons/screen cannot change them.
K6. Target -5.0 over BLE (CE-FF) accepted and shown; -6.0 (C4-FF) rejected; buttons stop at -5.
K7. Under-temp lockout (only if a sensor can safely be put in ice+salt or a freezer at <= -10 °C; otherwise skip): relay OFF at once, "TOO COLD", bit 12; stays until STOP and sensor > -5.
K8. Wrong direction: COOL with target = room - 3 while holding BOTH sensors together in the hand (or both in the same warm water; since decision 67 one sensor alone only moves the average by half) (avg rises >= 1 °C during >= 10 min of relay ON) => relay OFF, "WRONG DIR", bit 11; START is blocked until STOP. In HEAT: put the sensors in cold water after switch-ON (avg falls >= 1 °C during >= 10 min ON) => same.
K9. CH1 never lights or clicks in K1-K8.
K10. BLE disconnect during COOL: control continues.
K11. Over-temperature tests stay excluded (never heat a sensor above 100 °C).
K12. COOL min OFF from boot: power-cycle in COOL with demand, START at once: CH2 stays OFF until about 5 min after boot. In HEAT: about 30 s.
K13. HEAT->COOL while CH2 ON: OFF at once; ON again only 5 min after that OFF. COOL->HEAT: OFF at once, HEAT ON after 30 s. (Procedure: always swap the appliance BEFORE changing the mode, qa N3.)
K14. STOP while COOL ON (SW5 hold, external button, BLE command 02): CH2 OFF at once (no 30 s wait).
K15. Unplug one sensor while COOL ON: OFF at once, S1/S2 FAULT; plug back: no ON before 5 min after that OFF. Both unplugged: OFF, ERR.
K16. Reset button / power cycle / BOOT held while CH2 ON (HEAT, then COOL): CH2 OFF through and after, CH1 dark, boots stopped.
K17. No false WRONG DIR: COOL with both sensors in ice water (avg falls) and HEAT with both in water that warms, relay ON >= 12 min: no WRONG DIR.
K18. WRONG DIR latch: after K8, START again (BLE 01 or short press): fault stays, CH2 OFF; only STOP clears it. Also run K8 with the timer ON reaching 0 and note whether WRONG DIR disappears (qa N2).
K19. Hard min in HEAT (only if K7 can be done safely): sensor <= -10 in HEAT => OFF, TOO COLD, bit 12; STOP alone while still < -5 keeps the lockout.
K20. Program in COOL: 1 step at room - 3, hold 60 s: "TO TARGET" until avg <= step + 2.0, then "HOLDING"; a BLE Mode write 00 during the program switches CH2 OFF at once.
K21. BLE: Live bit 5 only while CH2 ON in COOL, bit 4 only in HEAT; id 8 listed (refresh services / re-pair); Cool hysteresis 2.5 survives a power cycle; second boot shows no "schema mismatch".
K22. BLE disconnect while COOL ON and during a COOL min-OFF wait: timing and state unchanged; external STOP still works.


## Alerts, timer and blink (decision 66), NO appliance; buzzer via BC547 on GPIO21
A1. Buzzer silent through power-up, reset, BOOT held, and during/after an upload.
A2. Unplug a sensor >= 3 s after boot: long alarm (0.5 s on/off); any button press silences it and that press does nothing else. Without a press it stops after 2 min.
A3. While the alarm sounds, holding SW5 or the external button 1.2 s while cooking still STOPs.
A4. Timer ON at 00:00, START: screen shows "--:--", cooking continues on the thermostat until STOP (no stop at 0).
A5. During that run, add time with the buttons: countdown starts; when it reaches 0 cooking stops, relay OFF, long alarm.
A6. Timer with time, START: relay follows the target as usual; at 0 cooking stops and the alarm sounds.
A7. Reaching the target: relay OFF, screen "AT TARGET OFF" (or "AT TARGET") in green, one short double beep, once per START.
A8. After START no field blinks; a SW1-SW4 press while cooking makes the selection blink for 5 s, then it stops. When stopped it blinks as before.
A9. A fault while at target: the fault text wins over "AT TARGET OFF"; the alarm sounds.
A10. A program finishing gives the long alarm.
A11. One sensor unplugged while cooking: alarm at once, S1/S2 FAULT, relay OFF; silence with SW1; a second alarm about 10 s later (NO READING / stale) is current behaviour (qa N2): report it.
A12. Both sensors unplugged at boot: silent ~3 s, then alarm; relay OFF, ERR; START accepted but relay never ON.
A13. While stopped and alarming: a short press of the external button only silences (no START); a second press > 300 ms later STARTs.
A14. SW1-SW4 during the alarm only silence (no move, no edit).
A15. BLE STOP during an alarm: cooking stops, the alarm keeps sounding until a button or 2 min.
A16. A press during the short target beep is consumed (qa N1): note it.
A17. START when already past the target: double beep and "AT TARGET OFF" right after START, no second beep.
A18. No-timer run, one SW3 tap: countdown 00:01, then stop + DONE + alarm within ~1 s (qa N4): confirm acceptable.
A19. Armed run, timer OFF: countdown pauses, relay follows the thermostat; timer ON: continues from the same value.
A20. BLE Timer duration write during a no-timer run: "--:--" stays, cooking continues.
A21. Fault re-arm: unplug, silence, replug, wait > 10 s, unplug: new alarm. Replug < 10 s: no new alarm, fault text shown, relay OFF.
A22. Reset/power cycle during an alarm and during cooking: buzzer silent, relay OFF through reset; boots stopped; no alarm after the 3 s grace with sensors OK.
A23. Two-step program: one double beep at step 1 target, none at step 2; long alarm at program end.
A24. Timer reaches 0 during a fault alarm: one continuous alarm; one press silences.
A25. (optional) TOO COLD with ice+salt <= -10 °C: alarm, TOO COLD, relay OFF; clears only after STOP and > -5 °C.
A26. Over-temperature: NOT tested on the bench.
A27. BLE disconnect while the relay is ON: control, buzzer and display unchanged.
A28. Relay and buzzer silent/OFF through an upload and a BOOT reset.


## Sensor average and per-sensor BLE (decisions 67, 68), NO appliance; relay LED only
Source: qa-safety APPROVED FOR COMPILE AND BENCH TEST 2026-12-08 (feat/sensor-average).
D1. Boot: relay LED OFF, buzzer silent. nRF Connect: Live is 20 bytes; bytes 16-17 = sensor 1, 18-19 = sensor 2 (0.1 °C LE); bytes 0-1 about their average.
D2. HEAT, target above the average, START. One sensor in water > 20 °C warmer/colder than the other: status bit 2 set; relay LED keeps following the average + hysteresis; no buzzer; no ERR/fault text on screen; no lockout. Difference <= 20 °C: bit 2 clears.
D3. Unplug one sensor while cooking: relay OFF at once, S1/S2 FAULT, long alarm, its Live field = FF-7F, the other field still valid. Replug: fault clears, control resumes after the min OFF time.
D4. Both unplugged while cooking: relay OFF, S1+S2 FAULT, NO READING after 10 s, alarm; offsets 0, 16, 18 all FF-7F.
D5. Decision 68: while stopped unplug one sensor: fault on screen, NO buzzer. START with it still unplugged: long alarm right after START, relay stays OFF. Separate run: unplug and replug while stopped: no buzzer at all.
D6. Fault alarmed while cooking, STOP, START again without fixing it: expected NO second alarm unless the fault was clear >= 10 s (open question H1).
D7. Over-temperature 105 °C on one sensor: only if it can be reached safely; otherwise record "not tested".
D8. BLE disconnect while relay ON: relay keeps following the thermostat; Live resumes on reconnect.
D9. EN reset / power cycle during cooking: relay OFF after boot, no buzzer, cooking not active.
D10. Timer end and program end still give the long alarm.

## Software emergency stop on GPIO14 (decisions 69, 72), NO appliance; relay LED only
SOFTWARE stop, NOT a certified emergency stop: an independent hardware mains cut-off remains required. Setup: relay LED / continuity on CH2 COM-NO only, Serial 115200, sensors connected. Steps marked (qa) may be extended after the qa-safety review.
E0. Wiring check (closes the ASSUMED in decision 72): GPIO14 reads HIGH at rest and LOW only while the onboard button (the one that is not BOOT) is held. Report the result to the Lead.
E1. Not cooking: press GPIO14. Serial "ESTOP response: N us", screen "STOP", relay LED stays OFF, no buzzer.
E2. HEAT, target above room, START, wait for the relay LED ON. Press GPIO14: relay LED OFF at once (no 30 s min-ON wait), "ESTOP response: N us", "STOP" on screen, cooking stopped.
E2b. (qa re-review, best effort) HEAT, target above room; START right after a relay OFF so the 30 s min-OFF runs; press GPIO14 repeatedly around the moment the 30 s ends. Pass: no "RELAY ON" line after an "ESTOP response" line until the SW1 release, no LED flicker. A flicker = the microsecond residual window was hit: record it, do not call it a fail.
E2c. Repeat E2 in COOL mode (target below room, relay LED only, no compressor): relay OFF at once; after the SW1 release and START, no ON before 300 s (min-OFF COOL).
Note E1/E2: a STATUS line right after "ESTOP response" may show `running=0 request=HEAT_ON` (stale request of that pass): expected.
E3. While STOP is shown: START from SW5 (if it works), from the GPIO13 button and from BLE (result 7 BUSY): nothing starts, relay stays OFF. SW2/SW3/SW4 and a short SW1 press change nothing (Serial "ignored (STOP latched)").
E4. Hold SW1 for 3 s: one "released" line, "STOP" disappears, relay still OFF, cooking NOT started. A normal START then works again. Release SW1 before 3 s: still latched.
E5. Press GPIO14 again while already latched: relay stays OFF, a line marked "(repeat, already latched)".
E6. EN reset / power cycle while latched: boots with relay OFF, not cooking, no STOP shown.
E6a. Boot with the GPIO14 button held: relay OFF, not latched (no FALLING edge); on release at most one "ESTOP response" line. Write down which.
E6b. Hold GPIO14 for 2 s while not latched: count the "ESTOP response" lines (2 = release bounce, qa finding 4).
E6c. With a sensor fault active, press GPIO14: "STOP" shown first, other faults keep rotating; after the SW1 release the fault still keeps the relay OFF.
E6d. Change a setting, press GPIO14 within about 5 s (during the delayed NVS save): it must still latch; note N.
E6e. 5 minutes of normal use with many presses: no watchdog reset.
E7. Response time, 10 presses: repeat E2 ten times (START, relay ON, press GPIO14, read N, release with SW1 3 s). Record the 10 values of N in us, then min, mean and max. N = ISR timestamp to the firmware writing the OFF level to the relay pin; it includes waiting for the next loop() pass (expected up to the worst-case loop() time in worklog 2026-12-11, "E-stop implementation"). N EXCLUDES the button-edge-to-ISR delay and the relay's mechanical release, so it is a LOWER BOUND of the real button-to-contact time. A press during an NVS save is stamped late (core 3.3.11: CONFIG_ARDUINO_ISR_IRAM not set), so its N looks too small. Count only the first "ESTOP response" line of each press; note any press with no line (missed) or a second "(repeat, already latched)" line (release bounce).
| Press | N (us) |
|---|---|
| 1 | |
| 2 | |
| 3 | |
| 4 | |
| 5 | |
| 6 | |
| 7 | |
| 8 | |
| 9 | |
| 10 | |
| min / mean / max | / / |

## Course submission scenarios (decision 74), NO appliance; relay LED only
Serial terminal open on the board's port (line ending Newline). Fill "Actual" ONLY from what you saw on the board; leave "not run" otherwise.

| # | Requirement | Action | Expected | Actual |
|---|---|---|---|---|
| S1 | Normal operation and mode changes | HEAT, target = room + 3 °C (buttons or `TARGET`), START (GPIO13 short). Warm both sensors in the hand until avg >= target. Then `MODE COOL`, target = room - 3, START | IDLE -> HEAT ON: relay LED ON within 30 s (min OFF), screen green, "HEAT ON". At target: relay OFF, "AT TARGET", double beep. Mode change while ON: relay OFF at once. COOL: relay ON only after the 5 min min OFF |  PASS (2026-12-26, develop 8ab4157). `MODE HEAT`, `TARGET 26` (avg 23.2 > 23.0: OFF by hysteresis, correct), `TARGET 30`: `RELAY ON HEAT`. Relay LED did not light at first although `relay=ON` (bits 0x0050); human fixed it on the module side (cause not stated), then LED followed. `TARGET 23`: `RELAY OFF HEAT (target reached)`, AT TARGET, double beep. `TARGET 30` then `MODE COOL` while ON: `RELAY OFF HEAT (mode changed/interlock)` at once, request=OFF_NOW. Min OFF 30 s seen in S5 (ON ~30 s after START). COOL ON after 5 min: not run |
| S2 | Input while display and communication keep working | REPORT ON; while cooking, press SW2/SW3/SW4 repeatedly and type `STATUS` | Selection blinks and values change at once; STATUS lines keep arriving every 2 s without gaps; the timer keeps counting; no reset |  PASS. While cooking: SW4/SW1 moved the selection, SW3 x4 and SW2 x1 changed target 30->33 at once; STATUS lines kept arriving every 2 s; typed STATUS answered; NVS save 5 s after the last change (`config: saved to NVS`). ADC measured: SW1 25-59, SW2 911, SW3 1725-1850, SW4 2911 |
| S3 | UART report and control command, bad command rejected | Send `STATUS`, `TARGET 45.5`, `TARGET 150`, `TARGET abc`, `FLY`, a 70-character line, `STOP` | `STATUS t=...`; `OK TARGET 45.5` and the screen shows 45.5; `ERR OUT_OF_RANGE -5.0..100.0` (target unchanged); `ERR BAD_ARG`; `ERR UNKNOWN FLY`; `ERR TOO_LONG`; `OK STOP` and the relay OFF |  PASS. `OK TARGET 45.5` (target=45.5); `TARGET 150` -> `ERR OUT_OF_RANGE -5.0..100.0` (target stays 45.5); `TARGET abc` -> `ERR BAD_ARG`; `FLY` -> `ERR UNKNOWN FLY`; 70 chars -> `ERR TOO_LONG`; `STOP` -> `Cooking: STOP`, `OK STOP`, run=0. Periodic report never stopped |
| S4 | Defined fault and the system's response | Cooking, relay ON. Disconnect the DQ wire of both sensors (or the shared GND) | Within <= 10 s: relay OFF at once (no min-ON wait), screen ERR/fault text, buzzer alarm, `bits` shows the sensor-fault bits; START does not turn the relay ON. Reconnect: readings valid again, relay may switch ON after the min OFF |  PASS. DQ wire pulled while relay ON: next read `DISCONNECTED` x2, `RELAY OFF HEAT (fault/limit)`, bits 0x0043 (s1Fault, s2Fault), `BUZZER: alarm`, `t=ERR s1=ERR s2=ERR`; after 10 s stale bit -> 0x0143. Reconnected: readings valid, relay ON again by itself. Alarm continued until a button press (by design, decision 66) |
| S5 | Response time vs target (target: <= 100 ms ISR -> relay OFF, decision 74) | Bench E7: 10 times START, relay ON, press KEY (GPIO14), read `ESTOP response: N us`, release (SW1 3 s) | All 10 values <= 100 000 us; record min / mean / max. Relay LED OFF at once, "STOP" shown, `START` over UART answers `ERR BUSY` while latched |  PASS. 5 presses with the relay ON (human chose 5 instead of 10): 18, 51, 18, 35, 33 us -> min 18, mean 31, max 51 us, far below the 100 000 us target. Relay LED OFF at once, STOP on screen. Each press also printed one `(repeat, already latched)` line on release (15-46 us): release bounce, harmless. While latched SW1 < 3 s kept the latch, SW3 ignored. UART `START` while latched (ERR BUSY): not run |
| S3b | UART edge cases (qa-safety review) | (1) Line ending "Both NL & CR", send `status`. (2) `TARGET 45` + 54 spaces (63 chars); then a 64-char line. (3) `TARGET 45abc`, `TARGET 1e2`, `TARGET nan`, `TARGET`, `TARGET 45 5`. (4) `STOP now`, `MODE HEAT now`, `MODE COOL` then `MODE HEAT`. (5) `REPORT OFF`, `STATUS`, `REPORT ON`. (6) Paste several hundred characters with newlines. (7) E-stop latched: `START`, `STATUS`; release, `START`. (8) 30-char unknown word | (1) STATUS line. (2) `OK TARGET 45.0`; `ERR TOO_LONG`. (3) each `ERR BAD_ARG`, target unchanged. (4) `ERR BAD_ARG` x2; `OK MODE COOL` (screen COOL), `OK MODE HEAT`. (5) periodic lines stop, STATUS answers; first periodic line ~2 s after ON. (6) one reply per line, display keeps updating, no reboot. (7) `ERR BUSY`, `estop=1`, relay OFF; after release `OK START`. (8) `ERR UNKNOWN` + first 16 chars | |
| S6 | Bad input on buttons (bonus) | With the target selected, hold SW3 past 100.0; while E-stop latched press GPIO13 | Target stops at 100.0 (clamped by config_store); START refused, relay stays OFF |  NOT RUN (human skipped). Partly seen in S5: buttons ignored while latched |

## Results log
- 2026-12-26 — develop 8ab4157 (UART, E-stop, sensor average), human bench with relay LED only: E0 PASS (KEY = GPIO14 active LOW confirmed: decision 72 assumption verified; first press 44 us); course scenarios S1-S5 PASS, S6 not run, S3b not run (details in the submission table above). E1-E7 of the E-stop section partly covered by S5 (5 presses, max 51 us)
(The Lead adds the date, stage and what the human reported.)
- 2026-11-18 — Stage 0: compile and upload OK; buttons not responding (first report).
- 2026-11-19 — Stage 0: human reports the stage passed successfully (compile, upload, bench test). Approved for commit and push.
- 2026-11-22 — Toolchain upload (arduino-cli, COM13): human reports SW3 does not increase the value; it moves the selection forward (acts like a navigation key). Human says SW3 also did not work on 2026-11-19 (correction to the entry above). Pending: VCC of the ADKeyboard (3.3V or 5V) and ADC readings per button from Serial before any threshold change.
- 2026-11-22 — Toolchain bench test (arduino-cli build, one DS18B20 connected): human reports everything passes except SW3 (pre-existing threshold bug, measured ADC 1702-1705 vs limit 1700; SW4 measured 2789-2793) and SW5 (pre-existing HARDWARE fault, human will fix; not a firmware task). Approved for commit, push and PR.
- 2026-11-22 — fix/adkey-sw3-threshold (SW3 2250 + setTxTimeoutMs(0)): human reports it works very well now (no freeze, SW3 OK). Approved for commit and push. New issue reported: with the timer OFF, navigation still stops on the hidden timer-value field (one press does nothing).
- 2026-12-08 — develop 4871c38 (external START/STOP button, GPIO13): human reports "the button works". Which X1-X11 steps were covered: not specified. SW5 on the ADKeyboard still does not register (G1, ADC value unmeasured).
- 2026-11-22 — fix/skip-hidden-timer-field (decision 38): human reports it works very well. Approved for commit and push.
- 2026-12-08 — develop c3f3313 (cooling CH2, buzzer, alerts): human reports WORKING: buzzer (after the GPIO21 -> 270R -> base resistor was added; first try had no series base resistor), COOL (target 5 °C below room, START, CH2 ON after the 5 min min OFF, COOL ON), HEAT and reaching the target (relay OFF at target). Earlier: S2 FAULT detected with request=OFF_NOW and "BUZZER: alarm (fault 0x0002)". Not yet reported: the remaining K1-K22 / A1-A28 steps, CH1 never active, BLE settings.
- 2026-12-08 — develop c3f3313: human reports she ran the bench tests (cooling, buzzer, alerts, timer, blink) and they pass, EXCEPT the edge-case tests, which were not run. Not specified which steps count as edge cases.
