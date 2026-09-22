/**
 * motors.h - Puente entre drive_logic y el L298N.
 *
 * drive_logic decide el duty; este modulo lo escribe en los GPIO. La
 * separacion es a proposito: la logica se prueba en el PC y aqui solo queda
 * codigo que no se puede probar sin la placa.
 *
 * Nada de lo que hay aqui bloquea: no hay un solo delay().
 */
#pragma once

#include <Arduino.h>
#include "car_config.h"
#include "drive_logic.h"

/**
 * Deja los 6 pines del L298N en un estado seguro (todo a LOW) lo antes
 * posible. Llamar en la PRIMERA linea de setup(), antes del Wi-Fi, la
 * camara y todo lo demas: cuanto antes se definan esos pines, menos tiempo
 * pasan flotando.
 */
void motorsPreInit();

/** Engancha el PWM a ENA/ENB. Devuelve false si el LEDC no acepta la
 *  combinacion de frecuencia y bits. */
bool motorsInit();

/** Avanza las rampas y escribe en el puente H. Llamar desde loop(). */
void motorsService(uint32_t nowMs);

/* ---------------------------------------------------------------------------
 * API de control, segura entre tareas.
 *
 * Las ordenes llegan desde la tarea del servidor web (nucleo 0) y las
 * rampas se calculan en loop() (nucleo 1). Toda la logica compartida esta
 * protegida por un spinlock dentro de motors.cpp; nadie mas toca el
 * DriveLogic directamente.
 * -------------------------------------------------------------------------*/
void motorsCommand(DriveCmd cmd, uint32_t nowMs);
void motorsHeartbeat(uint32_t nowMs);
void motorsSetSpeedLimit(uint16_t duty);
void motorsSetBrakeMode(BrakeMode mode);
void motorsSetFrictionRate(uint16_t dutyPerS);
void motorsEmergencyStop(uint32_t nowMs);
void motorsResume(uint32_t nowMs);

/** Foto coherente del estado de traccion, para la telemetria. */
struct DriveSnapshot {
  int16_t   left;
  int16_t   right;
  uint16_t  speedLimit;
  uint16_t  frictionRate;
  uint32_t  commandAgeMs;
  DriveCmd  cmd;
  StopCause stop;
  BrakeMode mode;
  bool      emergency;
};
DriveSnapshot motorsSnapshot(uint32_t nowMs);

/** true si el PWM se engancho correctamente. */
bool motorsReady();
