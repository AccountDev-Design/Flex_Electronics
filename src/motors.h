/**
 * motors.h - Control del L298N (4 motores DC en 2 canales).
 *
 * Primitiva unica: motorsDrive(izquierda, derecha) con valores con signo
 * de -100 a +100. Todo lo demas (avanzar, girar, ...) se construye encima.
 *
 * La rampa de aceleracion se aplica en motorsService(), que hay que llamar
 * en cada vuelta de loop(). Nada aqui bloquea.
 */
#pragma once

#include <Arduino.h>
#include "config.h"
#include "robot_state.h"

/** Pone los 4 pines en LOW cuanto antes. Llamar al principio de setup(). */
void motorsPreInit();

void motorsInit();

/** Llamar en cada vuelta de loop(): gestiona la rampa de velocidad. */
void motorsService();

/**
 * Primitiva de bajo nivel.
 * @param left  -100..+100 (negativo = marcha atras)
 * @param right -100..+100
 */
void motorsDrive(int left, int right);

/** Parada normal (rueda libre + rampa a cero). */
void motorsStop();

/** Parada de emergencia: corta el PWM en el acto, sin rampa. */
void motorsEmergencyStop();

/** Movimientos de alto nivel. speedPct = 0..100 */
void motorsForward(uint8_t speedPct);
void motorsBackward(uint8_t speedPct);
void motorsTurnLeft(uint8_t speedPct);
void motorsTurnRight(uint8_t speedPct);

/** true si algun motor tiene consigna distinta de cero. */
bool motorsMoving();

/** Consignas actuales ya rampeadas (para telemetria/depuracion). */
int  motorsCurrentLeft();
int  motorsCurrentRight();
