#include "suspension_map.h"

ServoCal suspSanitizeCal(ServoCal cal, uint16_t hardMin, uint16_t hardMax) {
  if (hardMin > hardMax) {
    const uint16_t t = hardMin;
    hardMin = hardMax;
    hardMax = t;
  }

  /* Si alguien invierte min y max por error, se ordenan en vez de generar
   * un recorrido negativo. */
  if (cal.minUs > cal.maxUs) {
    const uint16_t t = cal.minUs;
    cal.minUs = cal.maxUs;
    cal.maxUs = t;
  }

  if (cal.minUs < hardMin) cal.minUs = hardMin;
  if (cal.minUs > hardMax) cal.minUs = hardMax;
  if (cal.maxUs < hardMin) cal.maxUs = hardMin;
  if (cal.maxUs > hardMax) cal.maxUs = hardMax;

  if (cal.centerUs < cal.minUs) cal.centerUs = cal.minUs;
  if (cal.centerUs > cal.maxUs) cal.centerUs = cal.maxUs;

  cal.invert = cal.invert ? 1 : 0;
  return cal;
}

float suspClampPct(float pct) {
  if (pct < 0.0f)   return 0.0f;
  if (pct > 100.0f) return 100.0f;
  return pct;
}

uint16_t suspUsFromPct(const ServoCal &cal, float pct) {
  pct = suspClampPct(pct);
  if (cal.invert) pct = 100.0f - pct;

  float us;
  if (pct <= 50.0f) {
    const float span = (float)cal.centerUs - (float)cal.minUs;
    us = (float)cal.minUs + span * (pct / 50.0f);
  } else {
    const float span = (float)cal.maxUs - (float)cal.centerUs;
    us = (float)cal.centerUs + span * ((pct - 50.0f) / 50.0f);
  }

  /* Red de seguridad: pase lo que pase con la aritmetica, nunca se sale
   * del recorrido calibrado. */
  if (us < (float)cal.minUs) us = (float)cal.minUs;
  if (us > (float)cal.maxUs) us = (float)cal.maxUs;
  return (uint16_t)(us + 0.5f);
}

uint16_t suspTicksFromUs(uint16_t us, uint16_t pwmFreqHz) {
  if (pwmFreqHz == 0) return 0;
  /* us <= 2300 y freq <= 1526 (maximo del PCA9685) -> el producto cabe de
   * sobra en 32 bits sin desbordar. */
  uint32_t ticks = ((uint32_t)us * 4096UL * (uint32_t)pwmFreqHz) / 1000000UL;
  if (ticks > 4095UL) ticks = 4095UL;
  return (uint16_t)ticks;
}

float suspSlew(float cur, float target, float pctPerS, uint32_t dtMs) {
  if (pctPerS <= 0.0f || dtMs == 0) return cur;
  const float step = pctPerS * ((float)dtMs / 1000.0f);
  if (cur < target) {
    cur += step;
    if (cur > target) cur = target;
  } else if (cur > target) {
    cur -= step;
    if (cur < target) cur = target;
  }
  return cur;
}
