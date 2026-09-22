/**
 * hal_pwm.h - Capa fina sobre el LEDC del ESP32.
 *
 * La API del LEDC cambio entre arduino-esp32 2.x y 3.x:
 *
 *   2.x  uint32_t ledcSetup(uint8_t canal, uint32_t freq, uint8_t bits);
 *        void     ledcAttachPin(uint8_t pin, uint8_t canal);
 *        void     ledcWrite(uint8_t canal, uint32_t duty);      <- por CANAL
 *
 *   3.x  bool     ledcAttach(uint8_t pin, uint32_t freq, uint8_t bits);
 *        bool     ledcWrite(uint8_t pin, uint32_t duty);        <- por PIN
 *
 * Este shim deja una sola forma de llamar y evita llenar motors.cpp de
 * #if. Comprobado contra los encabezados reales de arduino-esp32 2.0.17 y
 * 3.0.7 (cores/esp32/esp32-hal-ledc.h).
 */
#pragma once

#include <Arduino.h>

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

#if ESP_ARDUINO_VERSION_MAJOR >= 3

static inline bool pwmAttach(uint8_t pin, uint8_t channel, uint32_t freq, uint8_t bits) {
  (void)channel;                  /* el core 3.x reparte canal y timer solo */
  return ledcAttach(pin, freq, bits);
}
static inline void pwmWrite(uint8_t pin, uint8_t channel, uint32_t duty) {
  (void)channel;
  ledcWrite(pin, duty);
}

#else   /* core 2.x */

static inline bool pwmAttach(uint8_t pin, uint8_t channel, uint32_t freq, uint8_t bits) {
  const double applied = ledcSetup(channel, freq, bits);
  if (applied == 0) return false;      /* frecuencia imposible con esos bits */
  ledcAttachPin(pin, channel);
  return true;
}
static inline void pwmWrite(uint8_t pin, uint8_t channel, uint32_t duty) {
  (void)pin;
  ledcWrite(channel, duty);
}

#endif
