/**
 * camera_stream.h - Camara y servidor MJPEG.
 *
 * El video vive en SU PROPIO servidor HTTP, en el puerto STREAM_PORT, con
 * su propia tarea. Es la razon de que mirar la camara no deje al panel de
 * control sin responder: son dos tareas y dos sockets distintos, y la
 * logica de conduccion va en loop(), en el otro nucleo.
 *
 * El sensor NO se da por supuesto: se lee su identificador en el arranque
 * y se informa de lo que hay de verdad.
 */
#pragma once

#include <Arduino.h>
#include "car_config.h"
#include "esp_camera.h"

/** Inicializa la camara. false si no se pudo (el carrito sigue rodando). */
bool cameraInit();

/** Arranca el servidor de video. Requiere cameraInit() correcto. */
bool cameraStartServer();

bool cameraOk();

/** Nombre del sensor detectado ("OV5640", "OV2640", ...) o "desconocido". */
const char *cameraSensorName();

/** PID leido del sensor. 0 si no se pudo leer. */
uint16_t cameraSensorPid();

/** Resolucion maxima que admite el sensor detectado. */
framesize_t cameraSensorMaxFrameSize();

/** Resolucion en uso. */
framesize_t cameraFrameSize();
uint16_t    cameraWidth();
uint16_t    cameraHeight();

/**
 * Cambia la resolucion en caliente. Solo se puede BAJAR del tamano con el
 * que se inicializo el driver (CAM_FRAMESIZE_INIT): los buffers se
 * reservaron en el arranque con ese tamano.
 * @return false si el valor no es admisible.
 */
bool cameraSetFrameSize(framesize_t fs);

/** Tamano maximo seleccionable desde la web. */
framesize_t cameraMaxSelectableFrameSize();

/** true si hay alguien mirando el video ahora mismo. */
bool cameraStreaming();

/** Fotogramas por segundo MEDIDOS x10 (p.ej. 123 = 12,3 fps). 0 si no hay
 *  stream activo. No es un valor teorico: se cuenta sobre el envio real. */
uint16_t cameraFps10();

/** Fallos de captura acumulados. */
uint16_t cameraErrors();
