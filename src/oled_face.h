/**
 * oled_face.h - Las dos interfaces de la OLED.
 *
 *   MODO CARA     : dos ojos grandes con pupilas que siguen al cuello,
 *                   parpadeo y boca. Es lo que se ve cuando no pasa nada.
 *   MODO MENSAJE  : texto grande, en negrita, escrito letra a letra
 *                   (typewriter) y paginado, con una boca animada abajo
 *                   como si el robot estuviera hablando.
 *
 * Todo funciona con millis(): no hay ni un delay(). Mientras se escribe un
 * mensaje los motores, los ultrasonidos, los servos, la camara y el
 * servidor web siguen corriendo con normalidad.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

/* -------------------------------------------------------- expresiones ---*/
enum FaceMood : uint8_t {
  FACE_NORMAL = 0,
  FACE_CURIOUS,
  FACE_SURPRISE,
  FACE_THINKING,
  FACE_HAPPY,
  FACE_WORRIED,
  FACE_BLOCKED
};

/* ---------------------------------------------------------- prioridad ---*/
/* Cuanto mas alto, mas manda. Una lectura de temperatura (PRIO_SENSOR)
 * jamas puede tapar un aviso de choque (PRIO_CRITICAL). */
enum MsgPriority : uint8_t {
  PRIO_IDLE = 0,
  PRIO_INFO,
  PRIO_SENSOR,
  PRIO_TALK,
  PRIO_MANEUVER,
  PRIO_OBSTACLE,
  PRIO_CRITICAL
};

void faceInit();

/** Llamar en cada vuelta de loop(). Nunca bloquea. */
void faceService();

/**
 * Muestra un mensaje con efecto maquina de escribir.
 * @return true si se acepto (o se encolo), false si se descarto por
 *         tener menos prioridad que lo que ya se esta mostrando.
 */
bool faceSay(const char *utf8, MsgPriority prio, FaceMood mood);

/** Cambia la expresion de la cara durante holdMs (0 = permanente). */
void faceSetMood(FaceMood m, uint32_t holdMs);
FaceMood faceMood();

/** true mientras se este escribiendo o mostrando un mensaje. */
bool faceIsTalking();

/** Vacia la cola y vuelve al modo cara. */
void faceClearMessages();

/**
 * Direccion de la mirada, -1.0 .. +1.0 en cada eje.
 * La navegacion la engancha a la posicion del cuello para que los ojos
 * acompanen a la cabeza.
 */
void faceSetGaze(float xNorm, float yNorm);

/** Pantalla de arranque: hasta tres lineas centradas, sin typewriter. */
void faceBootScreen(const char *l1, const char *l2, const char *l3);

/** Sale de la pantalla de arranque y pasa al modo cara. */
void faceEndBoot();
