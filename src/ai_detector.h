/**
 * ai_detector.h - Interfaz comun de los detectores de vision.
 *
 * La idea es que el resto del robot no sepa NI LE IMPORTE que hay debajo:
 * la navegacion y el sistema de frases solo ven una etiqueta y una
 * confianza. Cambiar de modelo es cambiar la fabrica createDetector().
 *
 * Etiquetas canonicas (en ingles a proposito, para que un modelo entrenado
 * con COCO encaje sin traducciones raras). messages.cpp las convierte a
 * castellano con articulo:
 *
 *   "none"      nada relevante
 *   "person"    persona
 *   "moving"    algo que se mueve, sin identificar
 *   "obstacle"  masa grande que ocupa el campo de vision
 *   "bottle"    botella   \  solo si el backend que este activo
 *   "chair"     silla     /  las soporta de verdad
 *
 * IMPORTANTE: cada backend publica en supportedLabels() SOLO lo que sabe
 * reconocer. No se prometen categorias que el modelo no tenga.
 */
#pragma once

#include <Arduino.h>
#include "esp_camera.h"

struct Detection {
  char  label[20];
  float confidence;      /* 0.0 .. 1.0 */
  int   x, y, w, h;      /* caja, en pixeles del frame original */
  bool  valid;
};

class ObjectDetector {
public:
  virtual ~ObjectDetector() {}

  /** Reserva memoria y prepara el modelo. false = no utilizable. */
  virtual bool begin() = 0;

  /**
   * Analiza un frame. Debe ser rapido y NO puede bloquear mucho tiempo:
   * corre en una tarea de prioridad baja y la seguridad va por delante.
   * @return true si hay algo que reportar (out.valid marca si es relevante)
   */
  virtual bool detect(camera_fb_t *fb, Detection &out) = 0;

  /** Nombre legible del backend, para mostrarlo en el panel web. */
  virtual const char *name() const = 0;

  /** Categorias que este backend reconoce DE VERDAD. */
  virtual const char *const *supportedLabels(size_t &count) const = 0;

  /** Formato de pixel que necesita este detector. */
  virtual pixformat_t requiredFormat() const { return PIXFORMAT_RGB565; }
};

/** Crea el detector segun AI_BACKEND. Nunca devuelve nullptr. */
ObjectDetector *createDetector();
