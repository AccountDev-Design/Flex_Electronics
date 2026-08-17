/**
 * messages.h - Personalidad del robot.
 *
 * No hay ningun LLM aqui dentro: es un sistema local de plantillas y
 * fragmentos que se combinan segun el contexto (estado, sensores, camara).
 * El resultado es que el robot dice cosas distintas ante el mismo evento y
 * parece que tiene caracter, aunque por debajo sea una tabla de frases.
 *
 * Reglas que cumple:
 *   - nunca repite la misma variante dos veces seguidas;
 *   - cada categoria tiene su propio tiempo de descanso (cooldown);
 *   - los mensajes se pueden componer a partir de dos fragmentos;
 *   - los textos son cortos, porque la pantalla es de 1.3 pulgadas.
 *
 * La arquitectura deja hueco para que en el futuro una IA por Internet
 * genere la frase (ver messagesSetExternalProvider), pero el robot NO
 * necesita Internet para nada.
 */
#pragma once

#include <Arduino.h>
#include "config.h"
#include "robot_state.h"

enum MsgCategory : uint8_t {
  CAT_OBSTACLE = 0,
  CAT_SEARCHING,
  CAT_EXIT_FOUND,
  CAT_REAR_BLOCKED,
  CAT_STUCK,
  CAT_PERSON,
  CAT_OBJECT,
  CAT_TEMPERATURE,
  CAT_HUMIDITY,
  CAT_COLOR,
  CAT_MODE,
  CAT_IDLE_CHAT,
  CAT_COUNT
};

void messagesInit();

/** Emite una frase de la categoria indicada. */
bool messagesEmit(MsgCategory cat);

/** Igual, pero saltandose el cooldown (para eventos importantes). */
bool messagesEmitForced(MsgCategory cat);

/* --------------------------------------------------- mensajes con datos -*/

/**
 * Fusion camara + distancia: la frase cambia segun lo cerca que este.
 * @param label clave canonica del detector ("person", "bottle", ...)
 */
bool messagesObjectSeen(const char *label, float confidence, float distFrontCm);

bool messagesColorReport(ColorName c, float confidence);
bool messagesTemperature(float tempC, bool valid);
bool messagesHumidity(float hum, bool valid);

/** "La izquierda parece mas libre." tras comparar el barrido del cuello. */
bool messagesScanDecision(int8_t dir, float leftCm, float rightCm);

/** Aviso critico: maxima prioridad, se salta cualquier cosa en pantalla. */
bool messagesCritical(const char *text);

/** Anuncia el cambio de modo. */
bool messagesMode(bool autonomous);

/** Frase de relleno cuando lleva un rato sin pasar nada. */
bool messagesIdleChat();

/** Traduce una clave del detector a un sustantivo con articulo. */
const char *objectNounEs(const char *label);

/* --------------------------------------------------------------------------
 * Gancho para una IA externa OPCIONAL.
 *
 * El robot funciona al 100 % sin Internet. Si algun dia se quiere que las
 * frases las escriba un modelo en la nube, basta con registrar aqui una
 * funcion: si devuelve true se usa su texto, y si falla o no hay red se
 * cae solo al sistema local de plantillas.
 * ------------------------------------------------------------------------*/
typedef bool (*ExternalPhraseFn)(MsgCategory cat, const char *context,
                                 char *out, size_t outLen);
void messagesSetExternalProvider(ExternalPhraseFn fn);

/** Numero pseudoaleatorio 0..n-1 evitando repetir el ultimo de la categoria. */
uint8_t messagesPickVariant(MsgCategory cat, uint8_t n);
