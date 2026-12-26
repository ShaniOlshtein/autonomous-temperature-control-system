# UART command interface — contract (decision 74)

Owner of this spec: Lead. Implementation: `serial_cmd.h/.cpp` (owner control-logic).
Approved by the human under the blanket approval of decision 74 (2026-12-26).

## 1. Link
- Port: `Serial` = native USB CDC of the ESP32-S3 (`USBMode=hwcdc`, `CDCOnBoot=cdc`, `sketch.yaml`).
  The baud rate setting (115200 in `setup()`) has no effect on USB CDC; any terminal value works.
- Text, ASCII, one command per line. A line ends with `\n` (LF). A `\r` (CR) is ignored, so CRLF works.
- Case-insensitive: `start`, `START` and `Start` are the same command.
- Tools: Arduino IDE Serial Monitor (line ending "Newline" or "Both NL & CR"), or
  `arduino-cli monitor -p <PORT> --config baudrate=115200`.

## 2. Input buffer and non-blocking rules
- Line buffer: `SERIAL_CMD_LINE_MAX` = 64 bytes (including the terminating NUL, so at most 63 characters).
- A line longer than that is NOT executed: the extra characters are discarded until the next `\n`,
  then the reply is `ERR TOO_LONG` (buffer overflow protection).
- `serialCmdUpdate()` runs once per `loop()` pass (after `bleServiceUpdate()`, before `timerUpdate()`).
  It reads at most `SERIAL_CMD_MAX_BYTES_PER_PASS` = 64 bytes per pass (`Serial.available()` /
  `Serial.read()`), so a flood cannot stall the control loop. Never `delay()`, never waits for input.
- Output uses the existing non-blocking `Serial` (`Serial.setTxTimeoutMs(0)`, decision 37): with no host
  reading, output is dropped, never blocks.
- No heap use (no `String`): fixed `char` buffer, `strtof` / `strcmp`-style parsing.
- An empty line (only `\r\n` or spaces) is ignored, no reply.

## 3. Safety rules (AGENTS.md invariants)
- The UART module never touches a relay pin. START/STOP go through `cooking.*`
  (`cookingStartManual()`, `cookingStop()`); settings go through `config_store` setters.
- Range validation happens only in `config_store`. UART uses `CONFIG_SRC_INTERNAL` as the source, so an
  out-of-range value is REJECTED (`CONFIG_OUT_OF_RANGE`, no change), never clamped.
  ASSUMPTION (Lead): no new `ConfigSource` value is added (no `config_store.h` contract change);
  the BLE change callback then notifies the phone of a UART change as an INTERNAL change.
- While the software E-stop is latched, START is refused (`cookingStartManual()` returns `COOKING_BUSY`).
  STOP, settings and STATUS stay allowed (same as BLE, decision 72).

## 4. Commands
| Command | Action | Reply on success | Errors |
|---|---|---|---|
| `HELP` | list commands | `OK HELP: STATUS START STOP TARGET <C> MODE HEAT\|COOL REPORT ON\|OFF` | — |
| `STATUS` | one status line now | `STATUS ...` (format of section 5) | — |
| `START` | `cookingStartManual()` | `OK START` | `ERR BUSY` (E-stop latched or program running) |
| `STOP` | `cookingStop()` | `OK STOP` | — |
| `TARGET <value>` | `configSetTargetTemp(value, CONFIG_SRC_INTERNAL)` | `OK TARGET 45.0` (stored value, 0.1 C) | `ERR BAD_ARG` (missing / not a number / extra text), `ERR OUT_OF_RANGE -5.0..100.0` |
| `MODE HEAT` / `MODE COOL` | `configSetIsHot(true/false, CONFIG_SRC_INTERNAL)` | `OK MODE HEAT` | `ERR BAD_ARG` |
| `REPORT ON` / `REPORT OFF` | periodic report on/off (RAM only, default ON at boot) | `OK REPORT ON` | `ERR BAD_ARG` |
| anything else | nothing | — | `ERR UNKNOWN <first word, max 16 chars>` |

Number format for `TARGET`: optional sign, digits, optional `.` and digits (for example `45`, `45.5`, `-2.0`; `.5` and `45.` are also accepted). Hex, exponents, `inf`, `nan` => `ERR BAD_ARG`.
Parsed with `strtof`; the whole argument must be consumed (`45abc` => `ERR BAD_ARG`); NaN/inf => `ERR BAD_ARG`.
A command with an argument it does not take (`STOP now`) => `ERR BAD_ARG`.

Other modules keep printing their log lines on the same port (for example `Cooking: STOP`, relay changes,
`ESTOP response`). Command replies are recognised by their first word: `OK`, `ERR` or `STATUS`.
Security: the wired USB port is trusted (physical access); there is no authentication or rate limit on UART,
unlike BLE. Limits still cannot be raised (config_store ranges, safety.h constants), and NVS writes stay
deferred, so a flood cannot wear the flash. `TARGET` while a program runs is accepted (same as BLE) but
the program's step target controls until the program ends.

## 5. Report line (status report)
Printed every `SERIAL_CMD_REPORT_PERIOD_MS` = 2000 ms while REPORT is ON, and once for every `STATUS` command:

```
STATUS t=24.6 s1=24.5 s2=24.7 target=45.0 mode=HEAT run=1 relay=ON estop=0 timer=0 bits=0x0218
```
- `t`: average used for control (`sensorsGetCurrentTemp()`), `s1`/`s2`: per sensor (`sensorsGetSensorTemp(i)`);
  `ERR` instead of a number when the value is not valid (NaN or sensor fault).
- `target`: `configGetTargetTemp()`; `mode`: HEAT/COOL from `configGetIsHot()`.
- `run`: `cookingIsActive()` 0/1; `relay`: `safetyIsRelayOn()` ON/OFF; `estop`: `safetyIsEstopLatched()` 0/1.
- `timer`: `timerGetRemainingSeconds()` when the timer is enabled, else 0.
- `bits`: `safetyGetStatusBits()` as 4 hex digits (bit meanings in `safety.h`).
All values are read through the modules' getters (read only).

## 6. Examples (expected)
```
> START          < OK START
> TARGET 45.5    < OK TARGET 45.5
> TARGET 150     < ERR OUT_OF_RANGE -5.0..100.0
> TARGET abc     < ERR BAD_ARG
> MODE WARM      < ERR BAD_ARG
> FLY            < ERR UNKNOWN FLY
> (70 chars)     < ERR TOO_LONG
> START  (E-stop latched)  < ERR BUSY
```
