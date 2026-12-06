// config_store.cpp
// Thin settings holder, owner config-store. Stage 1: target clamped to the range in
// config_store.h (decision 45); hysteresis is a fixed default until Stage 2.
#include "config_store.h"
#include <math.h>

static float targetTemp = CONFIG_TARGET_DEFAULT_C;
static bool isHot = true;

float configGetTargetTemp()
{
  return targetTemp;
}

void configSetTargetTemp(float value)
{
  if (isnan(value))
  {
    return; // ASSUMPTION: an invalid number is ignored; Stage 2 reports it as a status code.
  }
  if (value < CONFIG_TARGET_MIN_C)
  {
    value = CONFIG_TARGET_MIN_C;
  }
  else if (value > CONFIG_TARGET_MAX_C)
  {
    value = CONFIG_TARGET_MAX_C;
  }
  targetTemp = value;
}

float configGetHysteresisC()
{
  return CONFIG_HYSTERESIS_DEFAULT_C;
}

bool configGetIsHot()
{
  return isHot;
}

void configSetIsHot(bool hot)
{
  isHot = hot;
}
