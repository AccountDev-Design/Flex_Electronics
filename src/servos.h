/**
 * servos.h - Cuello Pan/Tilt con dos SG90.
 *
 * El joystick de la web es PROPORCIONAL, no ocho botones: los ejes X e Y se
 * tratan por separado, asi que una diagonal mueve los dos servos a la vez y
 * cuanto mas lejos del centro este el dedo, mas rapido se mueve el cuello.
 *
 * Arbitraje IA / usuario: en cuanto el usuario toca el joystick manda el
 * usuario y la navegacion no puede tocar el cuello hasta que pasen
 * NECK_USER_PRIORITY_MS sin intervencion. Nunca se pelean por el servo.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

void servosInit();

/** Llamar en cada vuelta de loop(). Integra el joystick y suaviza. */
void servosService();

/**
 * Entrada del joystick de la web.
 * @param x -100..+100 (positivo = derecha)
 * @param y -100..+100 (positivo = arriba)
 * Llamarla ya marca al usuario como propietario del cuello.
 */
void servosSetJoystick(int x, int y);

/** El navegador solto el joystick. */
void servosReleaseJoystick();

/**
 * Consigna automatica de la navegacion.
 * Se IGNORA mientras el usuario tenga la prioridad.
 * @return true si se acepto.
 */
bool servosAutoTarget(int panDeg, int tiltDeg);

/** Centra el cuello. force=true ignora la prioridad del usuario. */
void servosCenter(bool force);

/** true si el usuario tiene ahora mismo el control del cuello. */
bool servosUserHasControl();

/** true si el cuello ya llego (dentro de tol grados) a su consigna. */
bool servosAtTarget(float tolDeg);

/** Posicion real actual (ya suavizada). */
int  servosPanDeg();
int  servosTiltDeg();

/** Consigna actual. */
int  servosPanTarget();
int  servosTiltTarget();

/**
 * Desplazamiento normalizado respecto al centro, -1.0 .. +1.0.
 * Lo usa la cara de la OLED para mover las pupilas con el cuello.
 */
float servosPanNorm();
float servosTiltNorm();
