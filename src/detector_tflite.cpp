/**
 * detector_tflite.cpp - Backend opcional con TensorFlow Lite Micro.
 *
 * ESTE ARCHIVO NO SE COMPILA POR DEFECTO. Solo entra si defines
 * AI_BACKEND = AI_BACKEND_TFLITE, y para eso hacen falta dos cosas que NO
 * vienen en el core de arduino-esp32:
 *
 *   1. la libreria esp-tflite-micro de Espressif, anadida en platformio.ini:
 *
 *        lib_deps =
 *            https://github.com/espressif/esp-tflite-micro.git
 *
 *   2. un modelo .tflite convertido a array de C en src/model_data.h
 *      (por ejemplo el person_detect de los ejemplos de TFLM: 96x96 en
 *      escala de grises, int8, ~300 KB de arena).
 *
 * QUE RECONOCE: el modelo person_detect original distingue UNICAMENTE
 * "hay persona" / "no hay persona". Por eso supportedLabels() solo declara
 * "person". Si cargas otro modelo (por ejemplo uno tipo COCO reducido),
 * amplia LABELS y decodeOutput() en consecuencia; el resto del robot no
 * hay que tocarlo, porque todo pasa por la interfaz ObjectDetector.
 */
#include "config.h"

#if AI_BACKEND == AI_BACKEND_TFLITE

#include "ai_detector.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"
#include "model_data.h"          /* debe definir g_model_data[] y g_model_len */

/* Tamano de entrada del modelo person_detect */
#define TFL_INPUT_W    96
#define TFL_INPUT_H    96
#define TFL_ARENA_SIZE (136 * 1024)

static const char *const TFLITE_LABELS[] = { "person" };

class TFLiteDetector : public ObjectDetector {
public:
  bool begin() override {
    /* La arena va a PSRAM: es grande y la SRAM interna hace falta para
     * las tareas rapidas (navegacion, ultrasonidos, servos). */
    m_arena = (uint8_t *)heap_caps_malloc(TFL_ARENA_SIZE, MALLOC_CAP_SPIRAM);
    if (!m_arena) m_arena = (uint8_t *)malloc(TFL_ARENA_SIZE);
    if (!m_arena) return false;

    m_model = tflite::GetModel(g_model_data);
    if (m_model->version() != TFLITE_SCHEMA_VERSION) return false;

    static tflite::MicroMutableOpResolver<5> resolver;
    resolver.AddAveragePool2D();
    resolver.AddConv2D();
    resolver.AddDepthwiseConv2D();
    resolver.AddReshape();
    resolver.AddSoftmax();

    static tflite::MicroInterpreter interpreter(m_model, resolver,
                                                m_arena, TFL_ARENA_SIZE);
    m_interpreter = &interpreter;
    if (m_interpreter->AllocateTensors() != kTfLiteOk) return false;

    m_input = m_interpreter->input(0);
    return m_input != nullptr;
  }

  const char *name() const override { return "TensorFlow Lite Micro"; }

  const char *const *supportedLabels(size_t &count) const override {
    count = sizeof(TFLITE_LABELS) / sizeof(TFLITE_LABELS[0]);
    return TFLITE_LABELS;
  }

  bool detect(camera_fb_t *fb, Detection &out) override {
    memset(&out, 0, sizeof(out));
    strcpy(out.label, "none");
    if (!m_interpreter || !fb || fb->format != PIXFORMAT_RGB565) return false;

    /* RGB565 -> gris 96x96 int8, que es lo que espera el modelo. */
    int stepX = fb->width  / TFL_INPUT_W;
    int stepY = fb->height / TFL_INPUT_H;
    if (stepX < 1) stepX = 1;
    if (stepY < 1) stepY = 1;

    int8_t *dst = m_input->data.int8;
    for (int y = 0; y < TFL_INPUT_H; y++) {
      int sy = y * stepY;
      if (sy >= (int)fb->height) sy = fb->height - 1;
      for (int x = 0; x < TFL_INPUT_W; x++) {
        int sx = x * stepX;
        if (sx >= (int)fb->width) sx = fb->width - 1;
        size_t idx = ((size_t)sy * fb->width + sx) * 2;
        uint16_t p = (uint16_t)(fb->buf[idx] << 8) | fb->buf[idx + 1];
        uint8_t r = (uint8_t)(((p >> 11) & 0x1F) << 3);
        uint8_t g = (uint8_t)(((p >> 5)  & 0x3F) << 2);
        uint8_t b = (uint8_t)((p & 0x1F) << 3);
        uint8_t gray = (uint8_t)(((uint16_t)r * 77 + (uint16_t)g * 151 +
                                  (uint16_t)b * 28) >> 8);
        dst[y * TFL_INPUT_W + x] = (int8_t)(gray - 128);   /* int8 con zero-point */
      }
    }

    if (m_interpreter->Invoke() != kTfLiteOk) return false;
    return decodeOutput(out, fb);
  }

private:
  /* Salida del person_detect: [no_person, person] en int8. */
  bool decodeOutput(Detection &out, camera_fb_t *fb) {
    TfLiteTensor *o = m_interpreter->output(0);
    if (!o) return false;

    int8_t noPerson = o->data.int8[0];
    int8_t person   = o->data.int8[1];
    if (person <= noPerson) return false;

    /* De int8 a probabilidad usando la cuantizacion real del tensor. */
    float conf = (person - o->params.zero_point) * o->params.scale;
    if (conf < 0.0f) conf = 0.0f;
    if (conf > 1.0f) conf = 1.0f;
    if (conf < 0.55f) return false;

    strncpy(out.label, "person", sizeof(out.label) - 1);
    out.confidence = conf;
    /* El modelo es un clasificador, no un detector: no hay caja real. */
    out.x = 0; out.y = 0; out.w = fb->width; out.h = fb->height;
    out.valid = true;
    return true;
  }

  const tflite::Model      *m_model       = nullptr;
  tflite::MicroInterpreter *m_interpreter = nullptr;
  TfLiteTensor             *m_input       = nullptr;
  uint8_t                  *m_arena       = nullptr;
};

static TFLiteDetector s_detector;

ObjectDetector *createDetector() { return &s_detector; }

#endif /* AI_BACKEND == AI_BACKEND_TFLITE */
