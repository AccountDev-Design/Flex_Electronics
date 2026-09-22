/**
 * suspension.h - Suspension de 4 ruedas con PCA9685 + 4 servos SG90.
 *
 * El PCA9685 genera los 4 PWM de 50 Hz, asi que los servos no gastan ni un
 * canal LEDC del ESP32-S3 (que hacen falta para el puente H y la camara).
 *
 * Las matematicas (calibracion, recorrido, cuentas del PCA9685) estan en
 * suspension_map.*, que se prueba en el PC. Aqui solo queda el I2C.
 *
 * Todas las consignas se mueven con velocidad limitada: ningun servo salta
 * de golpe de un extremo al otro.
 */
#pragma once

#include <Arduino.h>
#include "car_config.h"
#include "suspension_map.h"

/** Indices de rueda. Coinciden con los canales del PCA9685. */
enum SuspWheel : uint8_t {
  SUSP_FRONT_LEFT  = SUSP_CH_FRONT_LEFT,
  SUSP_FRONT_RIGHT = SUSP_CH_FRONT_RIGHT,
  SUSP_REAR_LEFT   = SUSP_CH_REAR_LEFT,
  SUSP_REAR_RIGHT  = SUSP_CH_REAR_RIGHT
};

/**
 * Arranca el I2C y el PCA9685 y coloca las 4 ruedas en la posicion de
 * reposo. Devuelve false si el chip no responde; en ese caso el resto de
 * funciones siguen siendo seguras de llamar (guardan la consigna pero no
 * escriben en el bus).
 */
bool suspensionInit();

/** Mueve las rampas y escribe en el PCA9685. Llamar desde loop(). */
void suspensionService(uint32_t nowMs);

/** Consigna de una rueda concreta, 0..100 % de recorrido. */
void suspensionSetWheel(uint8_t wheel, float pct);

/** Consigna del eje delantero (ruedas 0 y 1). */
void suspensionSetFront(float pct);

/** Consigna del eje trasero (ruedas 2 y 3). */
void suspensionSetRear(float pct);

/** Altura global: las 4 ruedas a la vez. */
void suspensionSetHeight(float pct);

/** Vuelve a la posicion de reposo configurada (SUSP_DEFAULT_PCT). */
void suspensionReset();

/** true si el PCA9685 respondio y se esta escribiendo de verdad. */
bool suspensionOk();

/** Consigna actual de una rueda (0..100). */
float suspensionTargetPct(uint8_t wheel);

/** Posicion actual ya suavizada de una rueda (0..100). */
float suspensionCurrentPct(uint8_t wheel);

/** Ancho de pulso que se esta enviando a una rueda, en microsegundos. */
uint16_t suspensionPulseUs(uint8_t wheel);

/** Errores de escritura I2C acumulados. Util en el panel de diagnostico. */
uint16_t suspensionErrors();
