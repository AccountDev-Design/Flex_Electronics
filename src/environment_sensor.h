/**
 * environment_sensor.h - DHT11 sin bloquear la CPU.
 *
 * La libreria clasica del DHT11 se come ~25 ms con las interrupciones
 * desactivadas, lo que es veneno para el WiFi y para los servos. Aqui el
 * protocolo se implementa como maquina de estados:
 *
 *   1. se baja la linea y se vuelve a loop()  (los 18 ms los cuenta millis)
 *   2. se suelta la linea y se arma una interrupcion por flanco
 *   3. la ISR solo apunta marcas de tiempo
 *   4. la decodificacion se hace luego, en frio
 *
 * Nunca se para el robot por el DHT11: si falla, se marca no disponible y
 * la navegacion sigue como si nada.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

void  envInit();

/** Llamar en cada vuelta de loop(). Nunca bloquea. */
void  envService();

/** Pide una lectura en cuanto sea posible (respetando el periodo minimo). */
void  envRequest();

float envTemperatureC();   /* NAN si no hay dato valido */
float envHumidity();       /* NAN si no hay dato valido */
bool  envValid();
bool  envHealthy();
