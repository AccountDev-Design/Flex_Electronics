/**
 * ultrasonic.h - Dos HC-SR04 con planificador NO bloqueante.
 *
 * Regla de oro: los dos sensores NUNCA se disparan a la vez. El
 * planificador es una maquina de estados que dispara el delantero, espera
 * a que su eco termine del todo, deja una separacion temporal y solo
 * entonces dispara el trasero.
 *
 * La medida del pulso se hace por interrupcion sobre el pin ECHO, asi que
 * aqui no hay ni un solo pulseIn() ni ningun while() esperando al sensor.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

void  ultraInit();

/** Llamar en cada vuelta de loop(). Nunca bloquea. */
void  ultraService();

/** Distancia filtrada en cm, o NAN si no hay lectura valida reciente. */
float ultraFront();
float ultraRear();

/** true si el sensor ha dado una lectura valida dentro de US_STALE_MS. */
bool  ultraFrontHealthy();
bool  ultraRearHealthy();

/** Ultima lectura cruda (sin filtrar) del sensor delantero, en cm. */
float ultraFrontRaw();

/**
 * Fuerza el reinicio del filtro del sensor delantero.
 * Se usa al mover el cuello: tras girar la cabeza las medidas anteriores
 * corresponden a otra direccion y mezclarlas falsearia el barrido.
 */
void  ultraResetFrontFilter();

/** Numero de ciclos completos (delantero+trasero) desde el arranque. */
uint32_t ultraCycles();
