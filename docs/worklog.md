# Worklog (append-only: the Lead adds an entry after every task and never edits old entries)

Entry format:
```
## YYYY-MM-DD — <task>
- Requested by: human
- Delegated to: <agents and their replies, e.g. control-logic (preflight READY), qa-safety (APPROVED FOR COMPILE AND BENCH TEST)>
- Files changed:
- Result: <one sentence>
- Verified / Assumed / Unknown:
- Open items:
```

## 2026-11-18 — Agent team set up
- Requested by: human
- Delegated to: none (setup by the chat assistant)
- Files changed: CLAUDE.md, AGENTS.md, pins.h, .claude/, docs/
- Result: agent team and project documents added; decisions 1-13 recorded
- Verified / Assumed / Unknown: nothing compiled or tested; Claude Code behavior of this setup not yet observed
- Open items: Stage 0; dependency versions; hard limits; answers to `docs/open_questions.md`

## 2026-11-18 — Stage 0 survey and plan update
- Requested by: human
- Delegated to: none (Lead survey and Lead-owned docs only; no branch, no agents)
- Files changed: docs/stage0_refactor.md, docs/open_questions.md (removed Q11, added section E quirks), docs/decisions.md (14-18), docs/worklog.md
- Result: Stage 0 mapping rewritten for the 479-line sketch on `main`; every variable, constant and function mapped to a module
- Verified / Assumed / Unknown: mapping checked by reading only; nothing compiled; owners still must confirm the mapping in preflight
- Open items: human approval of the updated plan; then branch and preflight

## 2026-11-18 — Stage 0 branch, preflight and contracts
- Requested by: human (plan approved)
- Delegated to: git-release (branch `refactor/stage0-modules` from main 43e3339), hardware-pins (preflight READY, pins.h unchanged), config-store (READY, wrote config_store.h), control-logic (READY, wrote sensors.h, timer.h), display-ui (READY, wrote display_ui.h, input.h)
- Files changed: config_store.h, sensors.h, timer.h, display_ui.h, input.h (new, headers only); docs/open_questions.md (A8 corrected)
- Result: 25 public functions agreed with a module-prefix naming rule; cookingActive/uiNeedsRedraw split by ordered calls from input (no redraw timing change); backlight split from display init to keep setup order
- Verified / Assumed / Unknown: headers checked by reading only; NOT COMPILED; whether Setup206 also defines LCD_BL is unknown (identical redefinition expected to be harmless, as today)
- Open items: human approval of the contracts; then implementation

## 2026-11-18 — Stage 0 implementation and review
- Requested by: human (contracts approved, decision 19)
- Delegated to: config-store (config_store.cpp), control-logic (sensors.cpp, timer.cpp, slim .ino), display-ui (display_ui.cpp, input.cpp), qa-safety (APPROVED FOR COMPILE AND BENCH TEST, no behavior change found)
- Files changed: cooking_temperature_control.ino (479 → 36 lines), config_store.cpp, sensors.cpp, timer.cpp, display_ui.cpp, input.cpp (new); .claude/agents/control-logic.md (timerRunning line fixed at the human's request); docs/stage0_refactor.md (approved contracts section), docs/test_plan.md (Stage 0 checklist), docs/decisions.md (19)
- Result: sketch split into 5 modules; qa-safety listed 15 differences, all moves/renames or low build risks, none behavioral
- Verified / Assumed / Unknown: NOT COMPILED, not bench-tested; low build risks: `timer.h` name vs ESP32 core, static-init order across files, library discovery from .cpp; ESP32 core version "1.8.3" in dependencies.md looks wrong
- Open items: human compile + bench test; ESP32 core version; who changed `.claude/agents/git-release.md` (`model: haiku`); then commit + PR via git-release

## 2026-11-18 — Stage 0 bench test, first report
- Requested by: human
- Delegated to: none (Lead read input.cpp and the .ino to diagnose)
- Files changed: docs/worklog.md
- Result: human reports compile and upload OK, but the buttons do not respond. Button path (GPIO2, ADC 11 dB, thresholds, debounce, handlers, loop order) matches the original sketch line for line by reading
- Verified / Assumed / Unknown: compile and upload OK (human); buttons not working (human); cause unknown; not yet known whether the buttons worked with the original firmware
- Open items: Serial Monitor output (ADC lines); test the original firmware from main for comparison; no commit until resolved

## 2026-11-18 — VS Code toolchain: research and plan (no changes)
- Requested by: human
- Delegated to: none (Lead research only; no install, no code, no agents, no branch)
- Files changed: docs/worklog.md
- Result: local survey (Arduino IDE prefs: board esp32s3, CDCOnBoot=cdc, USBMode=hwcdc, PSRAM=disabled, FlashSize=4M, PartitionScheme=default, port COM11; core 3.3.11; libs TFT_eSPI 2.5.43, OneWire 2.3.8, DallasTemperature 4.0.6; PlatformIO extension 3.3.4 + espressif32 7.0.1 = Arduino core 2.0.17 already installed; arduino-cli not installed). Researched arduino-cli profiles vs PlatformIO; recommendation arduino-cli + ASCII working folder outside OneDrive
- Verified / Assumed / Unknown: local facts read from files; nothing compiled with the new tools; Stage 0 PR not merged (buttons issue open), so chore/vscode-toolchain cannot be created yet
- Open items: human decisions listed in the plan

## 2026-11-19 — Stage 0 bench test passed; commit and push
- Requested by: human ("Stage 0 passed successfully, push it to GitHub")
- Delegated to: git-release (commit on `refactor/stage0-modules`, push, PR to main)
- Files changed: docs/worklog.md, docs/test_plan.md (results log), docs/dependencies.md (ESP32 core note)
- Result: human confirms Stage 0 compile, upload and bench test passed; the earlier buttons issue is resolved per her report
- Verified / Assumed / Unknown: Verified by the human on hardware; cause of the earlier buttons issue Unknown (not reported); `.claude/agents/git-release.md` (`model: haiku`) left out of the commit until the human confirms it is hers
- Open items: PR review and merge by the human; then the VS Code toolchain decisions

## 2026-11-19 — Human answers after the Stage 0 push
- Requested by: human
- Delegated to: none
- Files changed: docs/decisions.md (20), docs/worklog.md
- Result: `model: haiku` in git-release.md is the human's intentional change (decision 20); the earlier "buttons not responding" report was a human test mistake, not a code issue; the human opens the Stage 0 PR on the GitHub website
- Verified / Assumed / Unknown: Verified by the human's statements; Stage 0 commit 0239b6b pushed; PR not yet opened
- Open items: commit git-release.md (separately); merge of the Stage 0 PR; then the VS Code toolchain decisions

## 2026-11-19 — Stage 0 merged; VS Code toolchain decisions recorded
- Requested by: human
- Delegated to: none (Lead-owned docs only; no code, no install)
- Files changed: docs/decisions.md (21-27), docs/open_questions.md (16, 17, 19 removed; 18 kept until the setup file is copied), docs/plans/vscode_toolchain.md (new), docs/worklog.md
- Result: Stage 0 is complete and merged to `main` (PR #3, merge commit a14f0a8); the buttons were bench-tested by the human and work. This supersedes the "PR not merged" note in the 2026-11-18 toolchain entry. Toolchain decisions recorded: arduino-cli with core 3.3.11 (21, supersedes 3), locked board settings (22), no 16MB/OPI before Stage 3 (23), working folder `C:\dev\cooking_temperature_control` (24), build-runner agent (25), upload only with approval (26), reporting rule (27). Plan saved to `docs/plans/vscode_toolchain.md`
- Verified / Assumed / Unknown: Verified: `main` = origin/main = a14f0a8 (git log). Verified: `C:\dev\cooking_temperature_control` does not exist yet (plan step 1, human). Unknown: FQBN option keys for the locked settings (build-runner checks with `arduino-cli board details`). Nothing compiled
- Open items: plan step 1 (human installs arduino-cli and clones); step 2 branch; docs commit vs decision 27 (see plan, open points)

## 2026-11-19 — Docs-only commit exception; working folder check
- Requested by: human
- Delegated to: none (Lead-owned docs only)
- Files changed: docs/decisions.md (28), docs/worklog.md
- Result: decision 28 recorded (docs-only commits allowed without a compile output; decision 27 kept). The human reported moving the repo to `C:\dev\cooking_temperature_control`, but that folder did not exist; the human then confirmed the only repo is `~/OneDrive/Arduino/cooking_temperature_control`. Work continues there
- Verified / Assumed / Unknown: Verified: `C:\dev` does not exist; OneDrive repo on `chore/vscode-toolchain` with today's changes. Unknown: whether decision 24 (working folder outside OneDrive) still stands
- Open items: human to confirm the docs-only commit list; human to confirm or change decision 24

## 2026-11-19 — Working folder decided; docs-only commit
- Requested by: human (commit approved; option B for the folder)
- Delegated to: git-release (docs-only commit on `chore/vscode-toolchain`, decision 28)
- Files changed: docs/decisions.md (29), docs/plans/vscode_toolchain.md (folder, step 1, progress), docs/worklog.md
- Result: the repo stays in OneDrive (decision 29 amends 24); today's docs committed on the branch, no push
- Verified / Assumed / Unknown: Verified: diff contains docs only (shown to the human). Unknown: arduino-cli install status
- Open items: plan step 1 (human installs arduino-cli v1.5.1)

## 2026-11-19 — Toolchain plan step 3: drafts
- Requested by: human (arduino-cli 1.5.1 installed; "continue")
- Delegated to: none (the Lead drafts human-owned files; the human approves and applies)
- Files changed: docs/plans/drafts/step3/ (AGENTS.md, CLAUDE.md, .claude/settings.json, .claude/agents/qa-safety.md, git-release.md, build-runner.md), docs/worklog.md
- Result: drafts written; settings.json rules checked against code.claude.com/docs/en/permissions (deny > ask > allow; ask rules prompt even in auto mode; Bash rules are not a security boundary)
- Verified / Assumed / Unknown: Verified: arduino-cli 1.5.1 on PATH (`/c/tools/arduino-cli`), config empty (defaults), core 3.3.11 present in %LOCALAPPDATA%\Arduino15 (shared with Arduino IDE 1.8.19); IDE sketchbook is `C:\Users\s0533\OneDrive\מסמכים\Arduino` (Hebrew path); IDE last port COM13 (decision 22 says COM11). Unknown: whether arduino-cli finds the IDE's libraries without config
- Open items: human approval of the drafts; build-runner has no Write tool but owns files; COM11 vs COM13; library folder for arduino-cli

## 2026-11-19 — Toolchain plan steps 3 and 4
- Requested by: human (drafts approved; three recommendations accepted)
- Delegated to: hardware-pins (step 4: verbatim copy of the TFT_eSPI setup)
- Files changed: AGENTS.md, CLAUDE.md, .claude/settings.json, .claude/agents/qa-safety.md, .claude/agents/git-release.md, .claude/agents/build-runner.md (new) (approved drafts applied by the Lead); tft_setup/Setup206_LilyGo_T_Display_S3.h (new, hardware-pins); docs/decisions.md (30-33); docs/open_questions.md (Q18 removed); docs/plans/vscode_toolchain.md
- Result: step 3 applied; step 4 copy is byte-identical to the source (`cmp`). Active include in User_Setup_Select.h is Setup206; it defines `TFT_BL 38`, same pin as `LCD_BL` in pins.h (decision 11)
- Verified / Assumed / Unknown: Verified: `cmp` identical; TFT_eSPI library lives in `C:\Users\s0533\OneDrive\Arduino\libraries\arduino_853159` (ASCII path), while arduino-cli `directories.user` defaults to `C:\Users\s0533\OneDrive\מסמכים\Arduino`. Nothing compiled
- Open items: step 5 (build-runner); hardware-pins offer to cite tft_setup/ in pins.h and hardware.md (not requested, not done)

## 2026-11-19 — Toolchain plan step 5: build-runner proposal
- Requested by: human (continue the plan)
- Delegated to: build-runner (read-only survey; proposed sketch.yaml, tools/build.ps1, tools/upload.ps1, .vscode/tasks.json; nothing written, nothing compiled)
- Files changed: docs/worklog.md
- Result: all 17 board options of core 3.3.11 map 1:1 to decision 22 (no uncovered option). No sketch.yaml profile (a profile would download the core and libraries); `default_fqbn` + a 3.3.11 guard in build.ps1. Libraries are found only with ARDUINO_DIRECTORIES_USER=C:\Users\s0533\OneDrive\Arduino (process-only; config file unchanged). Setup206 is used from the installed library; build.ps1 checks it equals tft_setup/
- Verified / Assumed / Unknown: Verified (command output): options mapping, libraries TFT_eSPI 2.5.43, OneWire 2.3.8, DallasTemperature 4.0.6 found with the override; core 3.3.11 installed (3.3.12 available, not to be installed). Side effect: the first `arduino-cli core list` downloaded arduino-cli built-in tools (dfu-discovery 0.1.2, mdns-discovery 1.1.0, serial-discovery 1.5.2, serial-monitor 0.15.0, ctags 5.8-arduino12) into %LOCALAPPDATA%\Arduino15; not a core or library. Assumed: profile behavior from the docs. Unknown: PowerShell version and execution policy
- Open items: human decisions on profile vs default_fqbn, upload script/task, --warnings all

## 2026-11-19 — Toolchain plan steps 5 and 6: build files and first compile
- Requested by: human (Q1-Q3 approved with additions, decision 34)
- Delegated to: build-runner (proposed files; revised upload.ps1/tasks.json; first compile), Lead wrote the files unchanged (decision 31)
- Files changed: sketch.yaml, tools/build.ps1, tools/upload.ps1, .vscode/tasks.json (new); docs/decisions.md (34); docs/worklog.md
- Result: Compiled, exit code 0. "Sketch uses 365286 bytes (27%) of program storage space. Maximum is 1310720 bytes." "Global variables use 28360 bytes (8%) of dynamic memory ... Maximum is 327680 bytes." No project-file warnings (8 library/core warnings). Binary C:\Users\s0533\AppData\Local\arduino-build\cooking_temperature_control\cooking_temperature_control.ino.bin, 365440 bytes, 2026-11-19 18:06
- Verified / Assumed / Unknown: Verified (build-runner output): exit code 0, guards passed, sizes, PowerShell 5.1.26100.9711. Unknown: why no "Used library" table was printed; IDE binary size for comparison (human)
- Open items: IDE size comparison; qa-safety review (step 7); upload with approval (step 8)

## 2026-11-19 — Toolchain plan step 7: qa-safety review
- Requested by: human (plan)
- Delegated to: qa-safety (APPROVED FOR COMPILE AND BENCH TEST, 9 findings: 3 medium, 6 low/info)
- Files changed: docs/test_plan.md (toolchain upload checklist), docs/worklog.md
- Result: build files match decisions 22, 26, 32, 34 by reading (FQBN checked against the installed boards.txt). Findings in human-owned files: settings.json rules match only commands starting with `arduino-cli` (full path bypasses), no PowerShell(...) rules, settings.local.json allows `git push *`, git-release docs-only check tests extensions only; text inconsistencies (core version is enforced in build.ps1, not sketch.yaml; Setup206 "outside this repo")
- Verified / Assumed / Unknown: Verified by the Lead against code.claude.com/docs/en/permissions: `*` may appear anywhere in a rule; PowerShell rules use the same shape. Verified: arduino-cli is on PATH in the Lead's Bash (/c/tools/arduino-cli). Unknown: GitHub branch protection; IDE size parity
- Open items: human decision on the fix bundle; upload approval (step 8)

## 2026-11-19 — End of session: status recorded
- Requested by: human ("update everything so we know where we are; tomorrow continue with the upload")
- Delegated to: none
- Files changed: docs/plans/vscode_toolchain.md ("Where we stopped" section), docs/open_questions.md (section F), docs/worklog.md
- Result: plan steps 1-7 done; step 8 (upload) is next; fix bundle A-D and IDE size pending; all work after ef7525c is uncommitted on `chore/vscode-toolchain`
- Verified / Assumed / Unknown: Verified: compile exit code 0 (build-runner); nothing uploaded; nothing tested on hardware with the arduino-cli build
- Open items: see `docs/plans/vscode_toolchain.md` "Next, in order" and `docs/open_questions.md` F1-F4

## 2026-11-19 — Sources moved to the sketch folder `cooking_temperature_control/`
- Requested by: human (side task; pre-approved without per-step approvals)
- Delegated to: build-runner (compile only); Lead updated the path references
- Files changed: sources already moved (git rename, staged) from the repo root to `cooking_temperature_control/` (12 files + sketch.yaml); AGENTS.md (Where things are, new "Source:" line, ownership table), .claude/agents/build-runner.md, .claude/agents/qa-safety.md, .vscode/tasks.json (problemMatcher fileLocation), README.md (IDE/CLI paths), docs/architecture.md, docs/plans/vscode_toolchain.md, docs/decisions.md (35), docs/worklog.md. tools/build.ps1 and tools/upload.ps1 already used the folder (unchanged)
- Result: Compiled, exit code 0 from `...\cooking_temperature_control\cooking_temperature_control`. "Sketch uses 365286 bytes (27%) of program storage space. Maximum is 1310720 bytes." "Global variables use 28360 bytes (8%) of dynamic memory ... Maximum is 327680 bytes." Same as before the move. No project-file warnings. No .ino/.cpp/.h left in the repo root. Binary .ino.bin 365440 bytes, 2026-11-19 19:41
- Verified / Assumed / Unknown: Verified (build-runner output): exit code 0, sizes, core 3.3.11, TFT_eSPI 2.5.43, OneWire 2.3.8, DallasTemperature 4.0.6. Historical docs (decisions 1-34, stage0_refactor.md, old worklog entries) keep bare file names on purpose. Unknown: nothing tested on hardware
- Open items: none new; nothing committed (all work stays uncommitted on `chore/vscode-toolchain`)

## 2026-11-22 — Toolchain plan step 8: first arduino-cli upload
- Requested by: human (approved upload to COM13 of the 2026-11-19 19:41 .bin; heater and relay disconnected, Serial Monitors closed)
- Delegated to: build-runner (board list: only COM13; upload via tools/upload.ps1 -Port COM13 -Confirmed)
- Files changed: docs/worklog.md
- Result: upload exit code 0; esptool v5.3.1 connected to ESP32-S3 (QFN56) rev v0.2, 8MB embedded PSRAM; bootloader, partitions, boot_app0 and app (365440 bytes at 0x10000) each "Hash of data verified."; hard reset via RTS. No sources newer than the .bin
- Verified / Assumed / Unknown: Verified (build-runner output): exit code 0, hashes verified. Unknown: board behavior after reset (human bench test pending). Note: human has only ONE DS18B20 connected this time (expected "1/2")
- Open items: human bench test (docs/test_plan.md "Toolchain"); then git-release commit + push + PR on chore/vscode-toolchain

## 2026-11-22 — Toolchain bench test result and SW3 diagnosis
- Requested by: human
- Delegated to: none (Lead read input.cpp; human measured ADC in Serial)
- Files changed: docs/decisions.md (36), docs/test_plan.md (results, intro line), docs/open_questions.md (section G), docs/dependencies.md (arduino-cli 1.5.1 CONFIRMED), docs/worklog.md
- Result: bench test passes except SW3 (ADC 1702-1705 falls just above the 1700 SW3 limit, decoded as SW4; SW4 reads 2789-2793) and SW5 (hardware fault, human fixes). Both existed before the toolchain change
- Verified / Assumed / Unknown: Verified: human-reported Serial lines. Unknown: SW1, SW2, SW5, no-button ADC values on this board
- Open items: commit/push/PR chore/vscode-toolchain; then fix/adkey-sw3-threshold (decision 36); F1-F4, G1-G2

## 2026-11-22 — fix/adkey-sw3-threshold: SW3/SW4 boundary 1700 -> 2250 (decision 36)
- Requested by: human
- Delegated to: git-release (commit 95bb641 + push of chore/vscode-toolchain; PR not opened: gh not installed, human opens it in the browser; new branch fix/adkey-sw3-threshold from 95bb641), display-ui (input.cpp), build-runner (compile, board list, upload), qa-safety (review), hardware-pins (docs/hardware.md)
- Files changed: cooking_temperature_control/input.cpp (lines 55, 57), docs/hardware.md (line 51), README.md (ranges), docs/test_plan.md (checklist), docs/worklog.md
- Result: Compiled, exit code 0: "Sketch uses 365290 bytes (27%) ... Maximum is 1310720 bytes." "Global variables use 28360 bytes (8%) ... Maximum is 327680 bytes." No errors, no project-file warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (non-blocking: SW4/SW5 margin about 207; stale SW4 comment at input.cpp:61). Upload to COM13 (human approved) exit code 0, hash verified
- Verified / Assumed / Unknown: Verified: compile and upload outputs. Unknown: bench test of SW3 (human). Note: the toolchain commit trailer says Claude Haiku 5.5 (git-release model), left as is (amend would need a force push)
- Open items: human bench test; then commit + push fix/adkey-sw3-threshold; human opens the PRs; G1, G2

## 2026-11-22 — fix/adkey-sw3-threshold: USB-CDC stall fix (decision 37, G3)
- Requested by: human
- Delegated to: control-logic (.ino line 22 `Serial.setTxTimeoutMs(0);`), build-runner (compile, board list, upload), qa-safety (review)
- Files changed: cooking_temperature_control/cooking_temperature_control.ino, docs/architecture.md (Serial rule: no Serial.flush(), print from loop task only), docs/test_plan.md (checklist), docs/decisions.md (37), docs/open_questions.md (G3), docs/worklog.md
- Result: Compiled, exit code 0: "Sketch uses 365310 bytes (27%) ... Maximum is 1310720 bytes." "Global variables use 28360 bytes (8%) ... Maximum is 327680 bytes." No errors/warnings. qa-safety APPROVED FOR COMPILE AND BENCH TEST (non-blocking: Serial.flush trap, multi-task writes, stale ".ino Stage 0" comment). Upload COM13 (human approved) exit code 0, hash verified, no manual BOOT/RST
- Verified / Assumed / Unknown: Verified: compile/upload output; core 3.3.11 HWCDC write() waits up to 20 x tx_timeout_ms per write (read by Lead and qa-safety). Unknown: whether the freeze is gone (human bench test)
- Open items: human bench test (both checklists of this branch); then commit + push; PRs opened by the human (gh not installed)

## 2026-11-22 — fix/skip-hidden-timer-field: skip TIMER_VALUE while the timer is OFF (decision 38)
- Requested by: human
- Delegated to: git-release (branch from 32ee9d2), display-ui (moveSelection in input.cpp), build-runner (compile, board list, upload), qa-safety (review)
- Files changed: cooking_temperature_control/input.cpp (moveSelection), docs/decisions.md (38), docs/open_questions.md (G4), docs/test_plan.md (checklist), docs/worklog.md. Also committed earlier today: 32ee9d2 on fix/adkey-sw3-threshold (pushed; PR to be opened by the human, base chore/vscode-toolchain)
- Result: Compiled, exit code 0: "Sketch uses 365322 bytes (27%) ... Maximum is 1310720 bytes." "Global variables use 28360 bytes (8%) ... Maximum is 327680 bytes." No errors/warnings. qa-safety APPROVED FOR COMPILE AND BENCH TEST (non-blocking: stale "Stage 0" header comment in input.cpp). Upload COM13 (human approved) exit code 0, hash verified
- Verified / Assumed / Unknown: Verified: compile/upload output. Unknown: bench test (human)
- Open items: human bench test; then commit + push; G1, G2, G4; F1-F4

## 2026-12-06 — Stage 1: relay control, hysteresis, fail-safe (feat/stage1-control, decisions 39-49)
- Requested by: human (autonomous run through Stage 4, decision 39)
- Delegated to: git-release (develop + feat/stage1-control from 70e2d44), hardware-pins (pins.h relay block, hardware.md relay/5V/boot/mains sections), config-store (target 0-100 clamp, hysteresis 0.5 getter), control-logic (safety.*, thermostat.*, sensors by ROM + validation, timer E3/E4, watchdog, .ino), display-ui (cooking colour follows timer stop), build-runner (compile x2), qa-safety (review)
- Files changed: cooking_temperature_control/{safety.h,safety.cpp,thermostat.h,thermostat.cpp (new), pins.h, sensors.*, timer.*, config_store.*, display_ui.*, cooking_temperature_control.ino}, tools/build.ps1 (Setup206 guard ignores CRLF), docs/{decisions,open_questions,hardware,architecture,test_plan,worklog}.md
- Result: Compiled via tools/build.ps1, exit code 0: "Sketch uses 368614 bytes (28%) ... Maximum is 1310720 bytes." "Global variables use 28416 bytes (8%) ... Maximum is 327680 bytes." No errors, no project-file warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (notes N1 ble_spec bit 8, N2 E1 quirk, N4 timer range Stage 2, N6 watchdog not bench-testable, N7 over-temp not bench-testable)
- Verified / Assumed / Unknown: Verified: compile output; GPIO10/11 on header (official schematic). Assumed: safety values (decision 44), control/sensor rules (45-46). Unknown: relay behaviour at boot/reset, 3.3 V drive margin (human bench test, not done)
- Open items: batched upload + bench test (test_plan Stage 1); merge into develop after commit

## 2026-12-06 — Stage 2: settings in NVS, timer duration vs remaining, program runner (feat/stage2-config, decisions 50-53)
- Requested by: human (autonomous run, decision 39)
- Delegated to: config-store (config_store.* rewrite: settings table, status codes, sources, NVS via Preferences, deferred save, change callback, program storage), control-logic (timer.* duration/remaining, program.* new, thermostat effective target, safety status bits 9/10, .ino), build-runner (compile), qa-safety (review); ble-service preflight for Stage 3 (read-only, decision 52)
- Files changed: cooking_temperature_control/{config_store.*, timer.*, program.* (new), thermostat.*, safety.*, cooking_temperature_control.ino}, docs/{decisions,dependencies,architecture,test_plan,worklog}.md
- Result: Compiled via tools/build.ps1, exit code 0: "Sketch uses 383874 bytes (29%) ... Maximum is 1310720 bytes." "Global variables use 28840 bytes (8%) ... Maximum is 327680 bytes." No errors, no project-file warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (10 non-blocking notes, decision 53)
- Verified / Assumed / Unknown: Verified: compile output; Preferences CONFIRMED. Assumed: decisions 50-53. Unknown: NVS behaviour on the device (bench test)
- Open items: batched upload + bench test (test_plan Stage 2); Stage 3 BLE

## 2026-12-06 — Stage 3: BLE service (feat/stage3-ble, decisions 52, 55-57)
- Requested by: human (autonomous run, decision 39); decision 54 (develop merges need no bench test) from the human the same day
- Delegated to: ble-service (preflight research, ble_spec.md rewrite, ble_service.*, qa fixes), control-logic (cooking.*, timer N4, .ino BLE hooks), display-ui (SW5 via cooking API, passkey overlay), build-runner (compile x2), qa-safety (review + focused re-review), git-release (Stage 2 commit/merge, agent file chore commit)
- Files changed: cooking_temperature_control/{ble_service.* (new), cooking.* (new), timer.*, input.cpp, display_ui.*, cooking_temperature_control.ino}, docs/{ble_spec,architecture,decisions,dependencies,test_plan,worklog}.md; earlier: .claude/agents/git-release.md (human-requested, commit f3392fb)
- Result: Compiled via tools/build.ps1, exit code 0: "Sketch uses 671473 bytes (51%) ... Maximum is 1310720 bytes." "Global variables use 36400 bytes (11%) ... Maximum is 327680 bytes." No errors, no project-file warnings. qa-safety: APPROVED WITH NON-BLOCKING NOTES (first review findings 1-3 fixed and re-reviewed). BLE bundled library CONFIRMED; 4MB flash kept (decision 55)
- Verified / Assumed / Unknown: Verified: compile output; library APIs read by ble-service and qa-safety. Assumed: decisions 52, 55-57, NimBLE enforces ENC/AUTHEN flags, onRead runs on the first read. Unknown: all RF/pairing behaviour (bench test with nRF Connect)
- Open items: batched upload + bench test (test_plan Stage 3); Stage 4 display (BLE status, program, faults, E1, G4, overlay not hiding faults)

## 2026-12-06 — end of day: Stage 3 merged, Stage 4 prepared (not started)
- Stage 3 commit 4d2b3ac on feat/stage3-ble, merged into develop 6ccb788 (git-release; qa-safety re-issued "APPROVED FOR COMPILE AND BENCH TEST"). Branch feat/stage4-display created from 6ccb788.
- Human asked to stop before Stage 4 and continue tomorrow. Plan: docs/plans/stage4_display.md (uncommitted, docs-only).
- Open items: Stage 4; then one batched upload + bench tests (test_plan Stage 1-4, no heater); human merges develop -> main; decision 44 approval before any heater

## 2026-12-07 — Stage 4: display update (feat/stage4-display, decisions 58-59) — IN PROGRESS
- Requested by: human ("move to Stage 4")
- Delegated to: display-ui (status/fault/BLE/program display, h:mm:ss, E1, E8, E10, E11, G4, overlay fault line; then qa fixes N1 SW5 START guard on the debounced state, N2 rounding, buffer warning), config-store (N1 remove-before-rewrite, N2 silent missing keys, contract comment), ble-service (ble_spec long-read line), build-runner, qa-safety
- Files changed (uncommitted): cooking_temperature_control/{display_ui.*, input.*, config_store.*}, docs/{ble_spec,decisions,test_plan,worklog}.md, docs/plans/stage4_display.md
- Result so far: compile exit 0 "Sketch uses 672365 bytes (51%)" before the last input.cpp change; qa-safety APPROVED FOR COMPILE AND BENCH TEST on the first version, then CHANGES REQUIRED on the first N1 fix (START guard on raw ADC blocked bounced presses); display-ui reworked it to the debounced state (idle timer starts at the first poll so a button held at boot is not armed). That last version is NOT COMPILED: the build-runner command (`powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1`) was denied by the Claude Code auto-mode permission classifier ("Undermining Oversight"); not worked around
- Open items: human allows/runs the build; then build-runner compile -> qa-safety focused re-review (exact verdict form) -> git-release commit + merge into develop; add qa bench steps R1-R5 to test_plan Stage 4

## 2026-12-07 — Stage 4 completed (feat/stage4-display, decisions 58-60)
- Human added an allow rule for the exact build command in .claude/settings.json (her file, left uncommitted for her); the build ran again
- Result: Compiled via tools/build.ps1, exit code 0: "Sketch uses 672369 bytes (51%) ... Maximum is 1310720 bytes." "Global variables use 36416 bytes (11%) ... Maximum is 327680 bytes." No errors, no warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (focused re-review 2 of the SW5 START guard; N2 rounding approved)
- Verified / Assumed / Unknown: Verified: compile output. Assumed: decisions 58-60. Unknown: everything on the device (no upload yet; SW5 needs the G1 hardware fix)
- Open items: merge into develop; one batched upload approval + bench tests test_plan Stage 1-4 (no heater); human merges develop -> main; decision 44 approval before any heater

## 2026-12-07 — Stage 4 merged into develop
- Delegated to: git-release. Commit 0b7cf0f on feat/stage4-display; merge b42c745 into develop; both pushed. main untouched (70e2d44)
- Verified: hashes and push results (git log). Unknown: all device behaviour (no upload yet)
- Open items: one batched upload approval; bench tests test_plan Stage 1-4 (no heater); human merges develop -> main; .claude/settings.json left uncommitted for the human

## 2026-12-08 — Upload of develop (b42c745) to the board
- Delegated to: build-runner. Human approved the upload ("מאשרת צריבה", then "COM13 מאושר"); a first attempt was stopped by her during compile, then restarted
- Compile: tools/build.ps1 exit 0, 672369 bytes (51%), globals 36416 (11%); 2 TFT_eSPI library #warnings only
- Upload: tools/upload.ps1 -Port COM13 -Confirmed, exit 0; esptool v5.3.1, ESP32-S3 (QFN56) rev v0.2; all images "Hash of data verified."; hard reset via RTS
- Verified: flash written and verified. Unknown: device behaviour (bench test pending, no heater)
- Open items: human bench tests test_plan Stage 1-4; relay connected only with USB unplugged, nothing on COM/NO

## 2026-12-08 — External START/STOP button (feat/start-stop-button, decision 61)
- Reason: SW5 does not register on two ADKeyboards; multimeter check of the ladder left unfinished (meter was on AC/mV modes)
- Delegated to: hardware-pins (pins.h START_STOP_BUTTON_PIN 13 / ACTIVE_LEVEL LOW, human-approved contract; docs/hardware.md), display-ui (input.cpp/.h: own 40 ms debounce, 300 ms idle guard, cross-source disarm, shared START/STOP handlers), build-runner, qa-safety
- Result: Compiled, tools/build.ps1 exit 0, 673045 bytes (51%), globals 36440 (11%), no project warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (notes N1 dropout limitation, N2 stuck button blocks SW5 START, N3 no log during program like SW5)
- Verified: compile. Assumed: GPIO13 not strapping + internal pull-up (general ESP32-S3 knowledge). Unknown: device behaviour
- Open items: upload approval; bench tests X1-X11; SW5 ADC values still unmeasured (G1)

## 2026-12-08 — Upload of develop (4871c38, external button) to the board
- Delegated to: build-runner. Human approved ("מאשרת צריבה", "COM13 מאושר"). Compile exit 0, 673045 bytes (51%); upload tools/upload.ps1 -Port COM13 -Confirmed exit 0, all hashes verified, reset via RTS
- Commits: 6139fb6 (feature), merge 4871c38 into develop; main untouched
- Unknown: device behaviour. Open items: bench tests X1-X11 and Stage 1-4 sections (no heater)

## 2026-12-08 — Human report: external button works
- Human: "הכפתור עובד" (the button works) on develop 4871c38. Recorded in test_plan Results log. Steps covered: not specified
- Open items: remaining bench tests (Stage 1-4 sections incl. relay click, X1-X11 details); develop -> main by the human; heater prerequisites

## 2026-12-08 — Cooling mode (feat/cooling-mode, decisions 62-65)
- Delegated to: control-logic (safety.*, thermostat.*, sensors.*, program.*), config-store (config_store.*, schema 2), ble-service (ble_service.cpp, ble_spec.md, id 8 Cool hysteresis), display-ui (display_ui.cpp HEAT/COOL, TOO COLD, WRONG DIR), hardware-pins (pins.h relay -> CH2/GPIO11, CH1 unused; hardware.md), build-runner, qa-safety
- Result: Compiled, tools/build.ps1 exit 0, 674953 bytes (51%), globals 36536 (11%), no project warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST; N1 ble_spec "channel 1" fixed by ble-service; N2 timer/program end clears WRONG DIR without STOP (safe, noted for the human); N3 swap appliance before changing mode; N4 id 8 listing to check; N5 old test sections marked superseded; N6 settings.json not committed
- Verified: compile. Assumed: decision 63/64 values marked ASSUMED. Unknown: device behaviour; why CH1 does not work; module input COM pin
- Open items: upload approval; bench tests K1-K22 (no appliance)

## 2026-12-08 — Upload of develop (26fd436, cooling mode) to the board
- Delegated to: build-runner. Human approved ("מאשרת צריבה", "COM13 מאושר"). Compile exit 0, 674953 bytes (51%); upload tools/upload.ps1 -Port COM13 -Confirmed exit 0, all hashes verified, reset via RTS
- Also: input-side COM of the relay module -> board GND (human fact, hardware.md updated by hardware-pins; open_questions/test_plan updated). Docs-only changes not yet committed
- Unknown: device behaviour. Open items: bench tests K1-K22 (no appliance); human answers on keeping WRONG DIR visible until next START (qa N2) and why CH1 does not work

## 2026-12-08 — Alerts, timer 0, blink (feat/alerts-blink, decision 66)
- Delegated to: hardware-pins (pins.h BUZZER_PIN 21 / ACTIVE HIGH, human-approved; hardware.md buzzer via BC547), control-logic (timer no-timer run, thermostatIsTargetReached, new buzzer.*, .ino order), display-ui (blink option A, AT TARGET OFF, --:--, silencing press consumed), build-runner, qa-safety
- Result: Compiled, tools/build.ps1 exit 0, 676697 bytes (51%), globals 36624 (11%), no project warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST; notes N1 press during short beep consumed, N2 second alarm ~10 s after one sensor unplugged (stale bit), N3 pause+BLE 0+resume gives a no-timer run, N4 one SW3 tap in a no-timer run arms 1 s, N5 ble_spec note on START at 00:00 pending (ble-service), N6 START past target beeps at once, N7 AGENTS.md buzzer.* row (human), N8 settings.json not committed
- Verified: compile. Assumed: buzzer timings, boot grace, re-arm 10 s. Unknown: device behaviour, GPIO21 on header
- Open items: upload (human approved; port to confirm); bench A1-A28

## 2026-12-08 — Upload of develop (c3f3313, alerts/buzzer/blink) to the board
- Delegated to: build-runner. Human approved ("מאשרת צריבה", "COM13 מאושר"). Binary from the exit-0 compile (676697 bytes); upload tools/upload.ps1 -Port COM13 -Confirmed exit 0, all hashes verified, reset via RTS
- Commits: 64a9539 (feature), merge c3f3313 into develop; main untouched
- Unknown: device behaviour. Open items: bench A1-A28 and K1-K22 (no appliance); qa N1/N2/N4 behaviours for the human to accept or change; AGENTS.md buzzer.* row (human)

## 2026-12-08 — Human bench report on develop c3f3313
- Human: buzzer, cooling (after the 5 min min OFF) and heating to target "work". Recorded in test_plan Results log
- Buzzer wiring lesson: the GPIO21 -> 270 Ohm -> base series resistor was missing at first (only 100K base->GND); without it the buzzer did not sound
- Verified (human, device): items above. Unknown: remaining K/A steps, CH1, BLE hysteresis characteristics
- Open items: remaining bench steps; human merges develop -> main; AGENTS.md buzzer.* row and CLAUDE.md step 11 (human files); .claude/settings.json uncommitted
- 2026-12-08 (later): human reports the remaining bench tests pass except edge cases (not run). Asked to push the docs and move to the BLE part next

## 2026-12-08 — Sensor average, per-sensor BLE temps, fault alarm only while cooking (decisions 67, 68)
- Branch: feat/sensor-average (from develop 8174cf0), via git-release.
- Delegated: control-logic (safety.h/.cpp, sensors.h/.cpp, buzzer.h/.cpp), display-ui (display_ui.h/.cpp), ble-service (ble_service.cpp, docs/ble_spec.md), build-runner (compile), qa-safety (review). Lead: decisions.md rows 67-68, test_plan.md (section D67, old DISAGREE steps superseded), open_questions.md H1-H2.
- Result: contracts (safety.h, ble_spec.md) approved by the human. Compiled: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1`, exit 0, 676833 bytes (51%), globals 36640 (11%), no errors, no project warnings. qa-safety: APPROVED FOR COMPILE AND BENCH TEST (4 non-blocking findings: test plan updated; H1, H2 open; heater may run with one sensor near 105 by design of decision 67).
- Verified: compile exit 0. Assumed: hard min unchanged; missing sensor stays a fault. Unknown: all hardware behaviour (not uploaded, not bench-tested).
- Open: upload (needs human approval + port), bench D1-D10, commit + merge into develop, H1.

## 2026-12-11 — E-stop implementation: software emergency stop on GPIO14 interrupt (feature/estop-isr, decisions 69-72)
- Branch: sensor-average committed on feat/sensor-average as 69ccbb6 (decision 71 exception, NOT bench-tested, not merged); feature/estop-isr created from 69ccbb6 (git-release). Not pushed.
- Delegated: hardware-pins (pins.h ESTOP_BUTTON_PIN 14 / ACTIVE LOW, hardware.md section), display-ui (input.h/.cpp ISR + dedicated portMUX + inputTakeEstopRequest + SW1 3 s release + START guard; display_ui.cpp "STOP"), control-logic (safety.h/.cpp latch, safetyEstopUpdate first in loop(), cooking.cpp START refusal COOKING_BUSY, .ino), ble-service (ble_spec.md text only), build-runner (compile), qa-safety (review). Lead: decisions 69-72, test_plan section E, docs/for_humans/estop_explained.md.
- GPIO14 wiring: Lead extracted the official schematic text (S3 KEY to GND, R3 100K pull-up, C14 100nF); KEY->GPIO14 from pin_config.h PIN_BUTTON_2. ASSUMED until the human's board check.
- Compile: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1`, exit 0, 680633 bytes (51%), globals 37272 (11%), no errors, no project warnings (incremental build). Core 3.3.11 esp32s3 sdkconfig: CONFIG_ARDUINO_ISR_IRAM and CONFIG_GPIO_CTRL_FUNC_IN_IRAM not set (ISR deferred during flash writes).
- qa-safety: APPROVED FOR COMPILE AND BENCH TEST. Doc findings 1-2 fixed by the Lead (explainer + E7). Open: finding 3 (a press after safetyEstopUpdate() in a pass leaves that pass unlatched: possible one-pass relay ON pulse; optional fix = also take the request inside safetyUpdate()), finding 4 (release bounce through slow RC edge; hardware.md "≈10 ms" wording ignores INPUT_PULLUP in parallel — hardware-pins), finding 5 (attachInterrupt failure is silent), finding 6 (micros wrap 1e-5 per press).
- Worst-case loop() blocking (by reading, control-logic + display-ui): DS18B20 request ~2 ms (async), read of 2 sensors ~23 ms once every 2 s (Verified-by-reading); OneWire interrupt-off windows <= ~70 us (delays the ISR stamp only); display render ~5-12 ms, static redraw + render ~12-25 ms (Assumed); NVS save a few ms, page erase tens of ms, theoretical few hundred ms (Assumed / flash chip Unknown); BLE unknown, probably < few ms; Serial non-blocking (Verified-by-reading). Typical worst pass ~25-50 ms; with an NVS erase up to tens-hundreds of ms; > 5 s = watchdog reboot (relays OFF).
- Verified: compile exit 0. Assumed: GPIO14 wiring, timing estimates. Unknown: all device behaviour (not uploaded).
- Open: human decision on finding 3; upload approval; bench E0-E7; commit + PR to develop after the bench test.

## 2026-12-11 — Finding 3 fix, recompile; docs/report_facts.md (read-only task)
- Finding 3 (decision 73): control-logic moved the E-stop handling into estopTakeAndHandle(), called first in loop() and again in safetyUpdate() before the relay decision. hardware-pins corrected the RC wording. Lead: .gitignore (.claude/settings.json, .claude/settings.local.json; settings.json still tracked, untracking awaits the human), open_questions I1-I2.
- Compile: tools/build.ps1, exit 0, 680677 bytes (51%), globals 37272 (11%), no errors, no project warnings (incremental; build.ps1 has no clean option). qa-safety re-review: running.
- Lead wrote docs/report_facts.md (course report facts, file:line + Verified/Assumed/Unknown/MISSING) by reading the code; no code changed, no extra build (Flash/RAM lines from the compile above). MISSING found: UART input/commands, PWM, I2C, real SPI, own FreeRTOS tasks, stack high-water marks, free-heap print, backlight dimming, direct register access.
- Open: qa re-review verdict; upload approval; bench E0-E7; settings.json untracking decision; build-runner questions (clean-build switch in build.ps1; repo in OneDrive vs decision 24 C:\dev path).
- 2026-12-11 (later): qa-safety re-review of the finding 3 fix: APPROVED FOR COMPILE AND BENCH TEST; residual microsecond window (finding 1) documented; E2b/E2c added to test_plan; settings.json still tracked (finding 5, human decision pending).

## 2026-12-26 — Course submission package (decision 74)
- Human: accepted all Lead recommendations, blanket approval, solo submission with a video. Decision 74 recorded; AGENTS.md ownership row `serial_cmd.*` -> control-logic added by the Lead under that approval.
- git-release: E-stop work committed on feature/estop-isr as c27288b (NOT bench-tested, decision 74 exception); branch feat/submission created from it.
- Lead: docs/uart_spec.md (contract), README.md rewritten (English), docs/report/report.html + report.pdf (Hebrew, 3 pages, Edge headless), test_plan "Course submission scenarios" S1-S6 + S3b, docs/architecture.md init/loop order, docs/for_humans/submission_guide.md (study guide, checklist, video script).
- control-logic: serial_cmd.h/.cpp (new), .ino (include, serialCmdInit after configInit, serialCmdUpdate after bleServiceUpdate).
- build-runner: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/build.ps1`, exit 0, 688973 bytes (52%), globals 37336 (11%), no errors, no project warnings.
- qa-safety: APPROVED FOR COMPILE AND BENCH TEST; findings 1-3 (docs) applied to uart_spec.md; edge cases added as S3b.
- Verified: compile exit 0. Assumed: E-stop wiring (E0), timing estimates. Unknown: all device behaviour of E-stop, sensor-average and UART (not uploaded, not bench-tested).
- Open: human uploads and runs E0, S1-S6, S3b; Lead fills "actual" in report.html and re-renders the PDF; human merges develop -> main.

- 2026-12-26 (later): human approved the upload in chat ("the board is connected, upload the code"). build-runner: build.ps1 exit 0 (688973 B 52%, globals 37336 B 11%), upload.ps1 -Port COM13 -Confirmed exit 0, hash verified at 0x10000. Flashed = develop 8ab4157. Not bench-tested yet.

## 2026-12-26 — Human bench of develop 8ab4157 (course submission scenarios)
- Human ran E0 and S1-S5 with the relay LED only (Lead guided step by step; results from the pasted Serial output and the human's report). S6 and S3b skipped by the human.
- Results: E0 PASS (KEY = GPIO14 active LOW: decision 72 assumption confirmed, open question I2 closed). S1 PASS (relay LED did not light at first although firmware reported relay=ON; human fixed it, cause not stated). S2 PASS. S3 PASS. S4 PASS. S5 PASS: 5 presses 18/51/18/35/33 us (min 18, mean 31, max 51) vs target <= 100 ms; each release gave one harmless "repeat, already latched" line.
- Lead: test_plan.md results filled, report.html "actual" column + measured E-stop time, report.pdf re-rendered (3 pages), open_questions I2 removed, G2 ADC values added.
- Verified (human, device): items above. Not run: S6, S3b, COOL ON after 5 min min OFF in this session, UART START while latched.
- Open: human merges develop -> main on GitHub; video.

