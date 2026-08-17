/**
 * camera_ai.h - Camara OV2640 + inferencia en tarea aparte.
 *
 * La inferencia corre en su propia tarea de FreeRTOS, en el core 0 y con
 * prioridad 1 (la mas baja util). Eso garantiza lo que pedia el usuario:
 * ver es importante, pero no chocar lo es mas, asi que la navegacion y los
 * ultrasonidos (core 1) nunca esperan a la camara.
 *
 * La tarea de IA NO toca la OLED ni los motores. Solo deja el resultado en
 * una zona protegida; el bucle principal lo recoge y decide que hacer.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

/** Inicializa la camara. false = no disponible (el robot sigue igual). */
bool cameraInit();
bool cameraOk();

/** Arranca la tarea de inferencia. Se puede llamar aunque la camara falle. */
void aiStart();

/**
 * Recoge un evento de deteccion NUEVO (uno solo por evento, con cooldown).
 * Pensado para llamarse desde loop(): asi las frases y la OLED se manejan
 * siempre desde el mismo hilo.
 * @return true si habia un evento sin consumir.
 */
bool aiTakeEvent(char *label, size_t labelLen, float &confidence);

/** Ultima deteccion vigente. Si ha caducado devuelve "none". */
void aiCurrent(char *label, size_t labelLen, float &confidence,
               uint32_t &lastDetectionMs);

const char *aiBackendName();
uint8_t     aiFps10();          /* fotogramas por segundo x10 */
uint32_t    aiFrameCount();

/**
 * Codifica el ultimo frame a JPEG para el stream MJPEG.
 * Devuelve memoria que hay que liberar con cameraStreamFree().
 */
bool cameraStreamFrame(uint8_t **jpgOut, size_t *lenOut);
void cameraStreamFree(uint8_t *jpg);
