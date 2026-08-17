/**
 * oled_driver.h - Driver propio para OLED I2C de 128x64 (SH1106 / SSD1306).
 *
 * Se escribe a mano en vez de usar Adafruit/U8g2 por tres razones:
 *   1. cero dependencias que descargar -> el proyecto siempre compila;
 *   2. control exacto del refresco PARCIAL por paginas, que es lo que
 *      permite animar la cara sin repintar los 1024 bytes cada vez;
 *   3. fuentes grandes y en negrita hechas a medida para una pantalla
 *      de 1.3 pulgadas.
 *
 * El buffer completo son 1024 bytes en SRAM interna: es pequeno y rapido,
 * y la PSRAM se reserva para los frames de camara, que si son grandes.
 */
#pragma once

#include <Arduino.h>
#include "config.h"
#include "font5x7.h"

#define OLED_CTRL_SH1106   1
#define OLED_CTRL_SSD1306  2

/** Autodetecta la direccion I2C (0x3C / 0x3D) e inicializa el panel. */
bool     oledInit();
bool     oledPresent();
uint8_t  oledAddress();
uint8_t  oledController();

/** Cambia de controlador en caliente y lo recuerda en NVS. */
void     oledSetController(uint8_t ctrl);

/* ------------------------------------------------------------ dibujo ----*/
void oledClear();
void oledFillAll(bool on);
void oledPixel(int x, int y, bool on);
void oledHLine(int x, int y, int w, bool on);
void oledVLine(int x, int y, int h, bool on);
void oledLine(int x0, int y0, int x1, int y1, bool on);
void oledRect(int x, int y, int w, int h, bool on);
void oledFillRect(int x, int y, int w, int h, bool on);
void oledCircle(int cx, int cy, int r, bool on);
void oledFillCircle(int cx, int cy, int r, bool on);
void oledEllipse(int cx, int cy, int rx, int ry, bool on);
void oledFillEllipse(int cx, int cy, int rx, int ry, bool on);
void oledRoundRect(int x, int y, int w, int h, int r, bool on);
void oledFillRoundRect(int x, int y, int w, int h, int r, bool on);

/* ------------------------------------------------------------- texto ----*/
/** Dibuja un glifo ya decodificado. Devuelve el ancho consumido. */
int  oledGlyph(int x, int y, uint8_t glyph, uint8_t scale, bool bold, bool on);

/** Ancho en pixeles de un caracter, incluido el espacio de separacion. */
int  oledCharAdvance(uint8_t scale, bool bold);
int  oledTextHeight(uint8_t scale);

/** Dibuja una cadena UTF-8 directamente (para textos cortos y fijos). */
int  oledText(int x, int y, const char *utf8, uint8_t scale, bool bold, bool on);

/** Ancho que ocuparia una cadena UTF-8. */
int  oledTextWidth(const char *utf8, uint8_t scale, bool bold);

/* ------------------------------------------------------------ refresco --*/
/**
 * Empieza un fotograma: guarda una copia del buffer y lo limpia.
 * Mientras dure el fotograma las primitivas NO marcan paginas sucias.
 */
void oledBeginFrame();

/**
 * Cierra el fotograma comparando con la copia anterior y marcando sucias
 * SOLO las paginas cuyos pixeles hayan cambiado de verdad.
 * Gracias a esto animar los ojos toca 2 paginas y no las 8.
 */
void oledEndFrame();

/**
 * Envia como mucho OLED_MAX_PAGES_PER_FLUSH paginas sucias.
 * Es lo que hace que la OLED no bloquee: en vez de mandar 1 KB de golpe,
 * el refresco se reparte entre varias vueltas de loop().
 */
void oledFlush();

/** Refresco completo. Solo para el arranque. */
void oledFlushAll();

bool oledHasDirty();
