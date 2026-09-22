/**
 * car_server.h - Access Point, panel web y protocolo de control.
 *
 * ARQUITECTURA ELEGIDA (y por que)
 * --------------------------------
 * - Servidor: esp_http_server, que ya viene en el core de arduino-esp32.
 *   No hace falta instalar AsyncTCP ni ESPAsyncWebServer, que son
 *   dependencias externas cuya version no se puede garantizar desde aqui.
 * - Control: WebSocket en el puerto 80 (/ws). Latencia baja, una sola
 *   conexion abierta, y se nota en el acto cuando el cliente desaparece.
 * - Respaldo: si el WebSocket no llega a abrirse, el panel sigue
 *   funcionando con GET /api/cmd y GET /api/state. Se pierde latencia,
 *   no funcionalidad.
 * - Video: servidor APARTE en el puerto 81 (camera_stream.cpp), con su
 *   propia tarea y sus propios sockets. Mirar el video no puede dejar sin
 *   atender un comando de conduccion.
 *
 * LIMITACIONES REALES
 * -------------------
 * - Un solo espectador de video a la vez.
 * - WS_MAX_CLIENTS clientes de control a la vez.
 * - El SoftAP del ESP32-S3 no es un router: con varios moviles conectados
 *   a la vez el video se resiente antes que el control.
 */
#pragma once

#include <Arduino.h>
#include "car_config.h"

/** Levanta el Access Point y el servidor de control. */
bool carServerBegin();

/** Difunde telemetria a los clientes WebSocket. Llamar desde loop(). */
void carServerService(uint32_t nowMs);

/** Clientes WebSocket conectados ahora mismo. */
uint8_t carServerWsClients();

/** true si el SoftAP se levanto. */
bool carServerApOk();

/** true si el servidor HTTP de control esta en marcha. */
bool carServerHttpOk();
