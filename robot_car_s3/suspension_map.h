/**
 * suspension_map.h - Matematicas de la suspension, SIN hardware.
 *
 * Convierte "porcentaje de recorrido" en ancho de pulso y en cuentas del
 * PCA9685, respetando la calibracion de cada servo y unos topes duros que
 * ninguna calibracion puede saltarse.
 *
 * Igual que drive_logic, no incluye Arduino.h: se compila y se prueba en el
 * PC (tools/host_tests/car/).
 */
#pragma once

#include <stdint.h>

/**
 * Calibracion de UN servo. Los SG90 no son todos iguales y el brazo de la
 * suspension tampoco queda igual montado en las 4 ruedas, asi que cada
 * canal tiene la suya.
 *
 *   minUs    -> carroceria abajo del todo
 *   centerUs -> posicion de reposo (no tiene por que estar en el medio
 *               exacto: la geometria de la suspension manda)
 *   maxUs    -> carroceria arriba del todo
 *   invert   -> 1 si ese servo esta montado en espejo
 */
struct ServoCal {
  uint16_t minUs;
  uint16_t centerUs;
  uint16_t maxUs;
  uint8_t  invert;
};

/**
 * Ordena y recorta una calibracion para que sea utilizable pase lo que
 * pase: min <= centro <= max y todo dentro de [hardMin, hardMax].
 * Llamar una vez en el arranque, antes de mover nada.
 */
ServoCal suspSanitizeCal(ServoCal cal, uint16_t hardMin, uint16_t hardMax);

/**
 * Porcentaje de recorrido -> ancho de pulso en microsegundos.
 *
 *   0   = minUs      (abajo)
 *   50  = centerUs   (reposo)
 *   100 = maxUs      (arriba)
 *
 * El tramo 0..50 y el 50..100 se interpolan por separado, asi que un centro
 * descentrado no deforma el recorrido. Valores fuera de 0..100 se recortan;
 * el resultado nunca sale de [minUs, maxUs].
 */
uint16_t suspUsFromPct(const ServoCal &cal, float pct);

/**
 * Microsegundos -> cuentas del PCA9685 (0..4095).
 * El PCA9685 divide cada periodo en 4096 pasos, asi que
 *   cuentas = us * 4096 * frecuencia / 1e6
 * A 50 Hz: 1500 us -> 307 cuentas.
 */
uint16_t suspTicksFromUs(uint16_t us, uint16_t pwmFreqHz);

/**
 * Avance limitado hacia la consigna (evita tirones y picos de corriente).
 * @param pctPerS velocidad maxima en % de recorrido por segundo
 * @param dtMs    tiempo transcurrido desde la llamada anterior
 */
float suspSlew(float cur, float target, float pctPerS, uint32_t dtMs);

/** Recorta un porcentaje a 0..100. */
float suspClampPct(float pct);
