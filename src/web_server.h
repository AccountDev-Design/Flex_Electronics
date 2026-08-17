/**
 * web_server.h - SoftAP + panel de control + telemetria.
 *
 * El ESP32-S3 crea SU PROPIA red WiFi: no hace falta router ni Internet.
 * El movil se conecta a la red del robot y abre 192.168.4.1.
 *
 * Se usa esp_http_server (viene en el core, sin librerias externas) con
 * DOS servidores:
 *   puerto 80 -> panel, API y WebSocket de telemetria/joystick
 *   puerto 81 -> stream MJPEG
 * Estan separados a proposito: asi mirar el video nunca deja al panel de
 * control sin responder.
 *
 * Los manejadores HTTP corren en sus propias tareas de FreeRTOS. Por eso
 * NUNCA tocan la OLED ni emiten frases: solo dejan peticiones anotadas que
 * el bucle principal recoge con webTakeActions().
 */
#pragma once

#include <Arduino.h>
#include <IPAddress.h>
#include "config.h"

/** Levanta el AP y los dos servidores. */
bool     webInit();

/**
 * Llamar en cada vuelta de loop(). Refresca la telemetria y la empuja a
 * los clientes por WebSocket. Nunca bloquea.
 */
void     webService();

uint8_t  webStationCount();     /* moviles asociados al AP        */
uint8_t  webWsClients();        /* clientes con WebSocket abierto */
IPAddress webIP();

/* Acciones que pide el usuario desde la web y que deben ejecutarse en el
 * hilo principal (porque acaban hablando por la OLED). */
enum WebAction : uint32_t {
  WACT_SAY_COLOR = 1u << 0,
  WACT_SAY_TEMP  = 1u << 1,
  WACT_SAY_HUM   = 1u << 2
};

/** Devuelve y limpia las acciones pendientes. */
uint32_t webTakeActions();
