/**
 * detector_heuristic.cpp - Detector de vision integrado, sin dependencias.
 *
 * QUE HACE DE VERDAD (y que no):
 *
 *   Este backend NO es una red neuronal. Es vision clasica: modela el fondo,
 *   busca lo que se mueve, saca la mancha mas grande y la clasifica por
 *   tamano y proporciones. Con eso distingue razonablemente bien:
 *
 *     - "person"    silueta alta y estrecha que se mueve  (confianza <= 0.70)
 *     - "moving"    algo que se mueve pero no identifica
 *     - "obstacle"  una masa ancha que ocupa buena parte del encuadre
 *
 *   NO reconoce botellas ni sillas ni objetos quietos, y por eso NO los
 *   declara en supportedLabels(). Para eso hace falta un modelo de verdad:
 *   ver detector_tflite.cpp y AI_BACKEND en config.h.
 *
 * Se eligio asi porque funciona siempre, cabe de sobra en el ESP32-S3 y no
 * obliga a descargar nada. Prometer "silla al 87 %" con esto seria mentir.
 */
#include "ai_detector.h"
#include "config.h"

#if AI_BACKEND == AI_BACKEND_HEURISTIC

#define GRID_W    AI_GRID_W
#define GRID_H    AI_GRID_H
#define GRID_N    (GRID_W * GRID_H)

#define MOTION_THRESHOLD   22      /* diferencia de gris para "se movio" */
#define BG_WARMUP_FRAMES   8
#define MIN_BLOB_AREA      25      /* de 1200 celdas ~ 2 % del encuadre  */

static const char *const HEURISTIC_LABELS[] = { "person", "moving", "obstacle" };

class HeuristicDetector : public ObjectDetector {
public:
  bool begin() override {
    memset(m_bg, 0, sizeof(m_bg));
    m_frames = 0;
    return true;
  }

  const char *name() const override { return "Heuristico (movimiento)"; }

  const char *const *supportedLabels(size_t &count) const override {
    count = sizeof(HEURISTIC_LABELS) / sizeof(HEURISTIC_LABELS[0]);
    return HEURISTIC_LABELS;
  }

  bool detect(camera_fb_t *fb, Detection &out) override;

private:
  void  downsample(camera_fb_t *fb);

  uint8_t  m_gray[GRID_N];
  uint8_t  m_bg[GRID_N];
  uint8_t  m_mask[GRID_N];
  uint16_t m_stack[GRID_N];
  uint32_t m_frames;
};

/* Reduce el frame a una rejilla de grises. Trabajar a 40x30 en vez de a
 * 320x240 es 64 veces menos trabajo y para detectar bultos sobra. */
void HeuristicDetector::downsample(camera_fb_t *fb) {
  const uint8_t *src = fb->buf;
  int stepX = fb->width  / GRID_W;
  int stepY = fb->height / GRID_H;
  if (stepX < 1) stepX = 1;
  if (stepY < 1) stepY = 1;

  for (int gy = 0; gy < GRID_H; gy++) {
    int sy = gy * stepY;
    if (sy >= (int)fb->height) sy = fb->height - 1;
    for (int gx = 0; gx < GRID_W; gx++) {
      int sx = gx * stepX;
      if (sx >= (int)fb->width) sx = fb->width - 1;

      size_t idx = ((size_t)sy * fb->width + sx) * 2;
      uint16_t p = (uint16_t)(src[idx] << 8) | src[idx + 1];   /* RGB565 */
      uint8_t r = (uint8_t)(((p >> 11) & 0x1F) << 3);
      uint8_t g = (uint8_t)(((p >> 5)  & 0x3F) << 2);
      uint8_t b = (uint8_t)((p & 0x1F) << 3);
      /* luminancia entera: (77R + 151G + 28B) >> 8 */
      m_gray[gy * GRID_W + gx] =
          (uint8_t)(((uint16_t)r * 77 + (uint16_t)g * 151 + (uint16_t)b * 28) >> 8);
    }
  }
}

bool HeuristicDetector::detect(camera_fb_t *fb, Detection &out) {
  memset(&out, 0, sizeof(out));
  strcpy(out.label, "none");

  if (!fb || fb->format != PIXFORMAT_RGB565 || fb->len < (size_t)(fb->width * fb->height * 2))
    return false;

  downsample(fb);
  m_frames++;

  /* --- 1. modelo de fondo -------------------------------------------- */
  if (m_frames <= BG_WARMUP_FRAMES) {
    memcpy(m_bg, m_gray, GRID_N);
    return false;                         /* aun calentando */
  }

  /* --- 2. mascara de movimiento --------------------------------------- */
  uint16_t motionPixels = 0;
  for (int i = 0; i < GRID_N; i++) {
    int d = (int)m_gray[i] - (int)m_bg[i];
    if (d < 0) d = -d;
    m_mask[i] = (d > MOTION_THRESHOLD) ? 1 : 0;
    if (m_mask[i]) motionPixels++;
  }

  /* El fondo se adapta despacio; donde hay movimiento, mas despacio aun,
   * para que un objeto que se para no se funda con el fondo al instante. */
  for (int i = 0; i < GRID_N; i++) {
    int rate = m_mask[i] ? 32 : 8;
    m_bg[i] = (uint8_t)(m_bg[i] + ((int)m_gray[i] - (int)m_bg[i]) / rate);
  }

  if (motionPixels < MIN_BLOB_AREA) return false;

  /* --- 3. mancha conectada mas grande (relleno iterativo, sin recursion) */
  int bestArea = 0, bestX0 = 0, bestY0 = 0, bestX1 = 0, bestY1 = 0;

  for (int start = 0; start < GRID_N; start++) {
    if (m_mask[start] != 1) continue;

    int sp = 0;
    m_stack[sp++] = (uint16_t)start;
    m_mask[start] = 2;                     /* 2 = ya visitado */

    int area = 0;
    int x0 = GRID_W, y0 = GRID_H, x1 = 0, y1 = 0;

    while (sp > 0) {
      uint16_t idx = m_stack[--sp];
      int x = idx % GRID_W, y = idx / GRID_W;
      area++;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;

      const int dx[4] = { 1, -1, 0, 0 };
      const int dy[4] = { 0, 0, 1, -1 };
      for (int k = 0; k < 4; k++) {
        int nx = x + dx[k], ny = y + dy[k];
        if (nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H) continue;
        int nidx = ny * GRID_W + nx;
        if (m_mask[nidx] != 1) continue;
        m_mask[nidx] = 2;
        if (sp < GRID_N) m_stack[sp++] = (uint16_t)nidx;
      }
    }

    if (area > bestArea) {
      bestArea = area;
      bestX0 = x0; bestY0 = y0; bestX1 = x1; bestY1 = y1;
    }
  }

  if (bestArea < MIN_BLOB_AREA) return false;

  /* --- 4. clasificacion por forma ------------------------------------- */
  int bw = bestX1 - bestX0 + 1;
  int bh = bestY1 - bestY0 + 1;
  float aspect = (bw > 0) ? ((float)bh / (float)bw) : 0.0f;
  float fill   = (float)bestArea / (float)(bw * bh);

  const char *label;
  float conf;

  if (aspect >= 1.30f && bh >= (GRID_H * 4) / 10 && bestArea >= 45 && fill > 0.35f) {
    /* Alto, estrecho, macizo y ocupando buena parte de la altura: es lo
     * que hace una persona de pie. La confianza se queda por debajo de
     * 0.70 a proposito: esto es una heuristica, no un clasificador. */
    label = "person";
    conf  = 0.42f + (float)bestArea / 900.0f;
    if (conf > 0.70f) conf = 0.70f;
  } else if (bw >= (GRID_W * 6) / 10 && bh >= GRID_H / 4) {
    label = "obstacle";
    conf  = 0.45f + (float)bestArea / 1600.0f;
    if (conf > 0.75f) conf = 0.75f;
  } else {
    label = "moving";
    conf  = 0.35f + (float)bestArea / 1200.0f;
    if (conf > 0.60f) conf = 0.60f;
  }

  strncpy(out.label, label, sizeof(out.label) - 1);
  out.label[sizeof(out.label) - 1] = 0;
  out.confidence = conf;
  /* caja devuelta en pixeles del frame original */
  out.x = bestX0 * (fb->width  / GRID_W);
  out.y = bestY0 * (fb->height / GRID_H);
  out.w = bw     * (fb->width  / GRID_W);
  out.h = bh     * (fb->height / GRID_H);
  out.valid = true;
  return true;
}

static HeuristicDetector s_detector;

ObjectDetector *createDetector() { return &s_detector; }

#endif /* AI_BACKEND == AI_BACKEND_HEURISTIC */
