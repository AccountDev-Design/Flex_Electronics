/**
 * hal_pwm.h - Capa fina sobre LEDC.
 *
 * La API de LEDC cambio entre el core 2.x y el 3.x de arduino-esp32.
 * Este shim permite que el resto del firmware compile con ambos sin
 * un solo #if disperso por el codigo.
 */
#pragma once

#include <Arduino.h>

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

#if ESP_ARDUINO_VERSION_MAJOR >= 3

static inline bool pwmAttach(uint8_t pin, uint8_t ch, uint32_t freq, uint8_t res) {
  (void)ch;                       /* el core 3.x asigna canal y timer solo */
  return ledcAttach(pin, freq, res);
}
static inline void pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
  (void)ch;
  ledcWrite(pin, duty);
}
static inline void pwmDetach(uint8_t pin, uint8_t ch) {
  (void)ch;
  ledcDetach(pin);
}

#else   /* core 2.x */

static inline bool pwmAttach(uint8_t pin, uint8_t ch, uint32_t freq, uint8_t res) {
  double got = ledcSetup(ch, (double)freq, res);
  if (got == 0) return false;
  ledcAttachPin(pin, ch);
  return true;
}
static inline void pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
  (void)pin;
  ledcWrite(ch, duty);
}
static inline void pwmDetach(uint8_t pin, uint8_t ch) {
  (void)ch;
  ledcDetachPin(pin);
}

#endif
