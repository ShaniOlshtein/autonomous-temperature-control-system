// UART command interface, contract docs/uart_spec.md (decision 74). Owner: control-logic.
// See serial_cmd.h for the rules (loop task only, non-blocking, never touches a relay pin).
#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "serial_cmd.h"
#include "config_store.h"
#include "cooking.h"
#include "safety.h"
#include "sensors.h"
#include "timer.h"

// Maximum characters of the unknown command word echoed in "ERR UNKNOWN <word>".
static constexpr uint8_t UNKNOWN_WORD_MAX = 16;

// Output buffer for one reply / report line (the longest STATUS line is about 110 characters).
static constexpr uint8_t OUT_LINE_MAX = 160;

static char lineBuf[SERIAL_CMD_LINE_MAX];
static uint8_t lineLen = 0;
static bool lineOverflow = false;   // true: characters are being discarded until the next '\n'

static bool reportOn = true;        // RAM only, ON at boot (spec section 4)
static unsigned long lastReportMs = 0;

// ---- Helpers ----------------------------------------------------------------------------------

static bool isSpace(char c)
{
  return c == ' ' || c == '\t';
}

// Writes "ERR" for a non-finite value, else the value with one decimal.
static void formatTemp(char* out, size_t size, float c)
{
  if (!isfinite(c))
  {
    snprintf(out, size, "ERR");
  }
  else
  {
    snprintf(out, size, "%.1f", c);
  }
}

static void printStatusLine()
{
  char t[12];
  char s1[12];
  char s2[12];
  formatTemp(t, sizeof(t), sensorsGetCurrentTemp());
  formatTemp(s1, sizeof(s1), sensorsGetSensorTemp(0));
  formatTemp(s2, sizeof(s2), sensorsGetSensorTemp(1));

  char target[12];
  formatTemp(target, sizeof(target), configGetTargetTemp());

  int timerS = timerIsEnabled() ? timerGetRemainingSeconds() : 0;

  char out[OUT_LINE_MAX];
  snprintf(out, sizeof(out),
           "STATUS t=%s s1=%s s2=%s target=%s mode=%s run=%d relay=%s estop=%d timer=%d bits=0x%04X",
           t, s1, s2, target,
           configGetIsHot() ? "HEAT" : "COOL",
           cookingIsActive() ? 1 : 0,
           safetyIsRelayOn() ? "ON" : "OFF",
           safetyIsEstopLatched() ? 1 : 0,
           timerS,
           (unsigned)safetyGetStatusBits());
  Serial.println(out);
}

// Strict number check for TARGET (spec section 4): optional sign, digits, optional '.' and
// digits. At least one digit. Rejects hex, exponents, "inf", "nan" before strtof() sees them.
static bool isPlainNumber(const char* s)
{
  if (*s == '+' || *s == '-')
  {
    s++;
  }
  bool digits = false;
  while (*s >= '0' && *s <= '9')
  {
    s++;
    digits = true;
  }
  if (*s == '.')
  {
    s++;
    while (*s >= '0' && *s <= '9')
    {
      s++;
      digits = true;
    }
  }
  return digits && *s == '\0';
}

static void cmdTarget(const char* arg)
{
  if (*arg == '\0' || !isPlainNumber(arg))
  {
    Serial.println("ERR BAD_ARG");
    return;
  }
  char* end = nullptr;
  float v = strtof(arg, &end);
  if (end == arg || *end != '\0' || !isfinite(v))
  {
    Serial.println("ERR BAD_ARG");
    return;
  }

  char out[OUT_LINE_MAX];
  ConfigStatus st = configSetTargetTemp(v, CONFIG_SRC_INTERNAL);
  if (st == CONFIG_OK)
  {
    snprintf(out, sizeof(out), "OK TARGET %.1f", configGetTargetTemp());
  }
  else if (st == CONFIG_OUT_OF_RANGE)
  {
    snprintf(out, sizeof(out), "ERR OUT_OF_RANGE %.1f..%.1f", CONFIG_TARGET_MIN_C, CONFIG_TARGET_MAX_C);
  }
  else
  {
    snprintf(out, sizeof(out), "ERR BAD_ARG");   // CONFIG_INVALID (NaN/inf; already filtered above)
  }
  Serial.println(out);
}

static void replyUnknown(const char* word)
{
  char shown[UNKNOWN_WORD_MAX + 1];
  uint8_t n = 0;
  while (word[n] != '\0' && n < UNKNOWN_WORD_MAX)
  {
    char c = word[n];
    shown[n] = (c >= 0x20 && c <= 0x7E) ? c : '?';   // never echo control characters
    n++;
  }
  shown[n] = '\0';

  char out[OUT_LINE_MAX];
  snprintf(out, sizeof(out), "ERR UNKNOWN %s", shown);
  Serial.println(out);
}

// Executes one complete line (NUL-terminated, '\r' already removed). Modifies the buffer.
static void executeLine(char* line)
{
  // Trim leading and trailing spaces.
  while (isSpace(*line))
  {
    line++;
  }
  size_t len = strlen(line);
  while (len > 0 && isSpace(line[len - 1]))
  {
    line[--len] = '\0';
  }
  if (len == 0)
  {
    return;   // empty line: ignored, no reply
  }

  // Split into the command word and the argument (rest of the line, leading spaces skipped).
  char* cmd = line;
  char* arg = line;
  while (*arg != '\0' && !isSpace(*arg))
  {
    arg++;
  }
  if (*arg != '\0')
  {
    *arg++ = '\0';
    while (isSpace(*arg))
    {
      arg++;
    }
  }
  bool hasArg = (*arg != '\0');
  // A one-word argument must not contain spaces ("MODE HEAT now" => BAD_ARG).
  bool argOneWord = hasArg && strpbrk(arg, " \t") == nullptr;

  if (strcasecmp(cmd, "HELP") == 0)
  {
    Serial.println(hasArg ? "ERR BAD_ARG" : "OK HELP: STATUS START STOP TARGET <C> MODE HEAT|COOL REPORT ON|OFF");
  }
  else if (strcasecmp(cmd, "STATUS") == 0)
  {
    if (hasArg)
    {
      Serial.println("ERR BAD_ARG");
    }
    else
    {
      printStatusLine();
    }
  }
  else if (strcasecmp(cmd, "START") == 0)
  {
    if (hasArg)
    {
      Serial.println("ERR BAD_ARG");
    }
    else
    {
      Serial.println(cookingStartManual() == COOKING_OK ? "OK START" : "ERR BUSY");
    }
  }
  else if (strcasecmp(cmd, "STOP") == 0)
  {
    if (hasArg)
    {
      Serial.println("ERR BAD_ARG");
    }
    else
    {
      cookingStop();
      Serial.println("OK STOP");
    }
  }
  else if (strcasecmp(cmd, "TARGET") == 0)
  {
    cmdTarget(arg);
  }
  else if (strcasecmp(cmd, "MODE") == 0)
  {
    if (argOneWord && strcasecmp(arg, "HEAT") == 0)
    {
      configSetIsHot(true, CONFIG_SRC_INTERNAL);
      Serial.println("OK MODE HEAT");
    }
    else if (argOneWord && strcasecmp(arg, "COOL") == 0)
    {
      configSetIsHot(false, CONFIG_SRC_INTERNAL);
      Serial.println("OK MODE COOL");
    }
    else
    {
      Serial.println("ERR BAD_ARG");
    }
  }
  else if (strcasecmp(cmd, "REPORT") == 0)
  {
    if (argOneWord && strcasecmp(arg, "ON") == 0)
    {
      if (!reportOn)
      {
        lastReportMs = millis();   // first periodic line one full period after switching ON
      }
      reportOn = true;
      Serial.println("OK REPORT ON");
    }
    else if (argOneWord && strcasecmp(arg, "OFF") == 0)
    {
      reportOn = false;
      Serial.println("OK REPORT OFF");
    }
    else
    {
      Serial.println("ERR BAD_ARG");
    }
  }
  else
  {
    replyUnknown(cmd);
  }
}

// ---- Public -----------------------------------------------------------------------------------

void serialCmdInit()
{
  lineLen = 0;
  lineOverflow = false;
  lineBuf[0] = '\0';
  reportOn = true;
  lastReportMs = millis();
}

void serialCmdUpdate()
{
  for (uint8_t i = 0; i < SERIAL_CMD_MAX_BYTES_PER_PASS && Serial.available() > 0; i++)
  {
    int b = Serial.read();
    if (b < 0)
    {
      break;
    }
    char c = (char)b;

    if (c == '\r')
    {
      continue;   // CR ignored, so CRLF works
    }
    if (c == '\n')
    {
      if (lineOverflow)
      {
        Serial.println("ERR TOO_LONG");   // the over-long line is never executed
      }
      else
      {
        lineBuf[lineLen] = '\0';
        executeLine(lineBuf);
      }
      lineLen = 0;
      lineOverflow = false;
      continue;
    }
    if (lineOverflow)
    {
      continue;   // discard until the next '\n'
    }
    if (c == '\0')
    {
      // ASSUMPTION (control-logic): a NUL byte is ignored (not in the spec); storing it would cut
      // the line short when it is parsed as a C string.
      continue;
    }
    if (lineLen >= SERIAL_CMD_LINE_MAX - 1)
    {
      lineOverflow = true;   // a 64th character: line too long
      continue;
    }
    lineBuf[lineLen++] = c;
  }

  unsigned long now = millis();
  if (reportOn && now - lastReportMs >= SERIAL_CMD_REPORT_PERIOD_MS)   // unsigned subtraction: wrap-safe
  {
    lastReportMs = now;
    printStatusLine();
  }
}
