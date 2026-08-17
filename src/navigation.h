/**
 * navigation.h - Maquina de estados del robot.
 *
 * loop() no lleva logica: solo llama a navService(). Toda la inteligencia
 * de movimiento vive aqui, repartida en estados cortos que entran, hacen
 * una cosa y salen. Ningun estado espera dentro de un while().
 *
 * Jerarquia de autoridad, de mas a menos:
 *   1. parada de emergencia de la web
 *   2. sensores de seguridad (HC-SR04)   <- por encima de la IA, siempre
 *   3. maquina de estados de navegacion
 *   4. camara / IA (solo sugiere: baja la velocidad y comenta)
 */
#pragma once

#include <Arduino.h>
#include "config.h"
#include "robot_state.h"

void      navInit();

/** Llamar en cada vuelta de loop(). Nunca bloquea. */
void      navService();

/* ------------------------------------------------------- control web ----*/
void      navSetMode(RobotMode m);
RobotMode navGetMode();

/** Comando de movimiento manual. Hay que renovarlo o salta el failsafe. */
void      navManualCommand(DriveCmd cmd);

void      navSetSpeed(uint8_t pct);
uint8_t   navGetSpeed();

/** STOP: prioridad maxima, corta el PWM al instante. */
void      navEmergencyStop();

/** Sale de la parada de emergencia. */
void      navResume();

/* ---------------------------------------------------------- consulta ----*/
NavState  navGetState();
uint8_t   navEscapeAttempts();
int8_t    navLastTurnDir();
void      navScanDistances(float &left, float &center, float &right);

/** Velocidad que la navegacion esta aplicando ahora mismo (0..100). */
uint8_t   navAppliedSpeed();
