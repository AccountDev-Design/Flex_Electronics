/**
 * color_sensor.h - TCS34725 con driver propio, no bloqueante.
 *
 * No se usa ninguna libreria externa: el TCS34725 son cuatro registros y
 * asi el firmware no depende de que se pueda descargar nada.
 *
 * El LED del modulo (GPIO47) solo se enciende durante la medida, para no
 * deslumbrar ni gastar corriente el resto del tiempo.
 */
#pragma once

#include <Arduino.h>
#include "config.h"
#include "robot_state.h"

/** @return false si el sensor no responde (el robot sigue funcionando). */
bool  colorInit();

/** Llamar en cada vuelta de loop(). Nunca bloquea. */
void  colorService();

/** Pide una medida ya (boton "LEER COLOR" de la web). */
void  colorRequest();

/** true si hay una medida en curso. */
bool  colorBusy();

ColorName colorLast();
float     colorConfidence();     /* 0..1 */
void      colorRaw(uint16_t &r, uint16_t &g, uint16_t &b, uint16_t &c);
bool      colorHealthy();
