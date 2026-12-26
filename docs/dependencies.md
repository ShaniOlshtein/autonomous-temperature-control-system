# Dependencies (libraries and versions)

Status: **CONFIRMED** (the human installed it and it compiled) · **REQUESTED** (an agent needs it, not installed yet) · **UNKNOWN**
Only the Lead edits this file. Find installed versions in Arduino IDE: Tools > Manage Libraries (filter: Installed) and Tools > Board > Boards Manager.

| Library | Version | Needed by | Status | Notes |
|---|---|---|---|---|
| ESP32 core (esp32 by Espressif Systems) | 3.3.11 | all | CONFIRMED | Stage 0 compiled and passed the bench test with it (2026-11-19). Official LilyGO note: newer cores may break TFT_eSPI |
| arduino-cli | 1.5.1 | build-runner | CONFIRMED | `C:/tools/arduino-cli`; compiled (exit 0) and uploaded (2026-11-19/22) with core 3.3.11 and the three libraries below (user dir `C:/Users/s0533/OneDrive/Arduino`) |
| Arduino IDE | 1.8.19 | human | CONFIRMED | LilyGO note: above 2.0.14 may break TFT_eSPI |
| TFT_eSPI | 2.5.43 | display-ui | CONFIRMED | requires `Setup206_LilyGo_T_Display_S3.h` selected in `User_Setup_Select.h` |
| OneWire | 2.3.8 | control-logic | CONFIRMED | already used by the sketch |
| DallasTemperature | 4.0.6 | control-logic | CONFIRMED | already used by the sketch |
| Preferences (bundled with ESP32 core) | core 3.3.11 | config-store | CONFIRMED | NVS storage, Stage 2 (decision 50); ships inside the core. Compiled exit 0 on feat/stage2-config (2026-12-06) |
| BLE (bundled with ESP32 core, NimBLE host) | core 3.3.11 | ble-service | CONFIRMED | Stage 3 (decision 52); compiled exit 0 on feat/stage3-ble from `.../esp32/3.3.11/libraries/BLE/src` (2026-12-06) |
| NimBLE-Arduino | - | ble-service | NOT NEEDED | superseded by decision 52 (bundled BLE library). 1.x and 2.x APIs differ: no BLE code before the version is CONFIRMED |

The libraries that the sketch already uses are probably installed, since it compiles for the human today. They become CONFIRMED once she reports their versions.
