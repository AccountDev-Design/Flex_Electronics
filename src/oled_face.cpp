#include "oled_face.h"
#include "oled_driver.h"

/* ====================== geometria de la cara ============================ */
#define EYE_W          44
#define EYE_H          36
#define EYE_R          12
#define EYE_L_CX       32
#define EYE_R_CX       96
#define EYE_CY         26
#define PUPIL_R         8
#define PUPIL_MAX_DX   11
#define PUPIL_MAX_DY    7
#define MOUTH_CX       64
#define MOUTH_CY       55

/* ====================== mensajes ======================================== */
#define MSG_MAX_GLYPHS 120
#define MSG_MAX_LINES   16
#define MSG_COLS        10      /* escala 2 -> 12 px por caracter */
#define MSG_LINES_PAGE   2      /* dos lineas grandes por pagina  */
#define MSG_TEXT_SCALE   2
#define MSG_LINE0_Y      7
#define MSG_LINE1_Y     26
#define MSG_MOUTH_CY    54

/* formas de boca */
enum MouthShape : uint8_t {
  M_CLOSED = 0, M_SMALL, M_MED, M_OPEN, M_ROUND, M_SMILE, M_SHAPE_COUNT
};

/* ====================== estado ========================================== */
enum Screen : uint8_t { SCR_BOOT = 0, SCR_FACE, SCR_MESSAGE };

static Screen      s_screen     = SCR_BOOT;
static FaceMood    s_mood       = FACE_NORMAL;
static uint32_t    s_moodUntil  = 0;

static float       s_gazeX = 0, s_gazeY = 0;          /* objetivo   */
static float       s_gazeXCur = 0, s_gazeYCur = 0;    /* suavizado  */

static uint32_t    s_nextFrameMs = 0;
static uint32_t    s_nextBlinkMs = 0;
static uint32_t    s_blinkStart  = 0;
static bool        s_blinking    = false;

/* --- mensaje en curso --- */
static uint8_t     s_glyphs[MSG_MAX_GLYPHS];
static uint16_t    s_glyphCount = 0;
static uint16_t    s_lineStart[MSG_MAX_LINES];
static uint8_t     s_lineLen[MSG_MAX_LINES];
static uint8_t     s_lineCount   = 0;
static uint8_t     s_page        = 0;
static uint8_t     s_pageCount   = 0;
static uint16_t    s_typed       = 0;
static uint16_t    s_pageGlyphs  = 0;
static uint32_t    s_nextCharMs  = 0;
static uint32_t    s_holdUntilMs = 0;
static bool        s_pageDone    = false;
static MsgPriority s_curPrio     = PRIO_IDLE;

/* --- boca hablando --- */
static uint8_t     s_mouth      = M_CLOSED;
static uint8_t     s_mouthPrev  = M_CLOSED;
static uint32_t    s_nextMouthMs = 0;

/* --- cola --- */
struct QueuedMsg {
  char        text[96];
  MsgPriority prio;
  FaceMood    mood;
};
static QueuedMsg s_queue[MSG_QUEUE_LEN];
static uint8_t   s_qHead = 0, s_qCount = 0;

/* --- pantalla de arranque --- */
static char s_boot[3][20];

/* ====================== utilidades ====================================== */

static void drawTextCentered(const uint8_t *g, uint8_t n, int y,
                             uint8_t scale, bool bold) {
  int adv = oledCharAdvance(scale, bold);
  int x   = (OLED_WIDTH - n * adv) / 2;
  if (x < 0) x = 0;
  for (uint8_t i = 0; i < n; i++) x += oledGlyph(x, y, g[i], scale, bold, true);
}

static void drawStrCentered(const char *utf8, int y, uint8_t scale, bool bold) {
  int w = oledTextWidth(utf8, scale, bold);
  int x = (OLED_WIDTH - w) / 2;
  if (x < 0) x = 0;
  oledText(x, y, utf8, scale, bold, true);
}

/* ====================== dibujo de los ojos ============================== */
/**
 * @param closed 0.0 = abierto del todo, 1.0 = cerrado del todo
 */
static void drawEye(int cx, int cy, int w, int h, bool isLeft, float closed) {
  int eh = (int)(h * (1.0f - closed));
  if (eh < 4) {
    /* Ojo cerrado: una raya gruesa. */
    oledFillRoundRect(cx - w / 2, cy - 2, w, 4, 2, true);
    return;
  }

  oledFillRoundRect(cx - w / 2, cy - eh / 2, w, eh, EYE_R, true);

  /* --- retoques por expresion ---------------------------------------- */
  switch (s_mood) {
    case FACE_THINKING:
      /* parpado a media asta */
      oledFillRect(cx - w / 2, cy - eh / 2, w, (int)(eh * 0.42f), false);
      break;

    case FACE_HAPPY: {
      /* Media luna: se borra un ovalo por debajo y queda un arco hacia
       * arriba, que es como se dibujan los ojos contentos. */
      oledFillEllipse(cx, cy + eh / 2 + 2, w / 2 + 2, eh / 2 + 1, false);
      break;
    }

    case FACE_WORRIED: {
      /* Cuna interior caida: triangulo negro en la esquina de dentro. */
      int top = cy - eh / 2;
      for (int i = 0; i < eh / 2; i++) {
        int len = (w / 2) - (i * w) / eh;
        if (len <= 0) continue;
        if (isLeft) oledHLine(cx + w / 2 - len, top + i, len, false);
        else        oledHLine(cx - w / 2,       top + i, len, false);
      }
      break;
    }

    case FACE_BLOCKED: {
      /* Aspa: expresion de "no puedo mas". */
      int r = w / 2 - 6;
      for (int t = -1; t <= 1; t++) {
        oledLine(cx - r, cy - r + t, cx + r, cy + r + t, false);
        oledLine(cx - r, cy + r + t, cx + r, cy - r + t, false);
      }
      return;                      /* sin pupila */
    }

    default: break;
  }

  /* --- pupila --------------------------------------------------------- */
  if (eh < 16) return;
  int pr = (s_mood == FACE_SURPRISE) ? 5 : PUPIL_R;
  int px = cx + (int)(s_gazeXCur * PUPIL_MAX_DX);
  int py = cy + (int)(s_gazeYCur * PUPIL_MAX_DY);
  if (s_mood == FACE_THINKING) py -= 3;

  /* La pupila no puede salirse del ojo. */
  int lim = eh / 2 - pr - 2;
  if (lim < 0) lim = 0;
  if (py > cy + lim) py = cy + lim;
  if (py < cy - lim) py = cy - lim;

  oledFillCircle(px, py, pr, false);
}

/* ====================== dibujo de la boca =============================== */
static void drawMouth(uint8_t shape, int cy) {
  switch (shape) {
    case M_CLOSED:
      oledFillRoundRect(MOUTH_CX - 15, cy - 1, 30, 3, 1, true);
      break;
    case M_SMALL:
      oledFillRoundRect(MOUTH_CX - 12, cy - 3, 24, 6, 3, true);
      break;
    case M_MED:
      oledFillEllipse(MOUTH_CX, cy, 14, 6, true);
      break;
    case M_OPEN:
      oledFillEllipse(MOUTH_CX, cy, 16, 9, true);
      break;
    case M_ROUND:
      oledFillCircle(MOUTH_CX, cy, 8, true);
      break;
    case M_SMILE:
    default:
      /* Arco: mitad inferior de una elipse, con grosor. */
      for (int t = 0; t < 3; t++) {
        for (int dx = -18; dx <= 18; dx++) {
          float k = 1.0f - (float)(dx * dx) / (18.0f * 18.0f);
          if (k < 0) k = 0;
          int dy = (int)(9 * sqrtf(k) + 0.5f);
          oledPixel(MOUTH_CX + dx, cy - 4 + dy - t, true);
        }
      }
      break;
  }
}

/** Boca de reposo segun la expresion. */
static void drawIdleMouth() {
  switch (s_mood) {
    case FACE_HAPPY:    drawMouth(M_SMILE,  MOUTH_CY); break;
    case FACE_SURPRISE: drawMouth(M_ROUND,  MOUTH_CY); break;
    case FACE_CURIOUS:  drawMouth(M_SMALL,  MOUTH_CY); break;
    case FACE_THINKING:
      oledFillRoundRect(MOUTH_CX - 4, MOUTH_CY - 1, 18, 3, 1, true);
      break;
    case FACE_WORRIED:
      /* arco hacia abajo */
      for (int dx = -15; dx <= 15; dx++) {
        float k = 1.0f - (float)(dx * dx) / (15.0f * 15.0f);
        if (k < 0) k = 0;
        int dy = (int)(6 * sqrtf(k) + 0.5f);
        oledPixel(MOUTH_CX + dx, MOUTH_CY + 4 - dy, true);
        oledPixel(MOUTH_CX + dx, MOUTH_CY + 5 - dy, true);
      }
      break;
    case FACE_BLOCKED:
      oledFillRect(MOUTH_CX - 16, MOUTH_CY - 1, 32, 3, true);
      break;
    default:            drawMouth(M_CLOSED, MOUTH_CY); break;
  }
}

/**
 * Elige la siguiente forma de boca mientras "habla".
 * Se evita a proposito la secuencia 1-2-1-2: se rechaza repetir la ultima
 * forma y, la mitad de las veces, tambien la anterior. Asi el movimiento
 * parece natural en vez de un metronomo.
 */
static void nextMouthShape() {
  static const uint8_t pool[] = {
    M_SMALL, M_MED, M_OPEN, M_MED, M_SMALL, M_ROUND, M_CLOSED, M_MED, M_OPEN
  };
  uint8_t cand = s_mouth;
  for (uint8_t tries = 0; tries < 5; tries++) {
    cand = pool[random(sizeof(pool))];
    if (cand == s_mouth) continue;
    if (cand == s_mouthPrev && random(100) < 50) continue;
    break;
  }
  s_mouthPrev = s_mouth;
  s_mouth     = cand;
  s_nextMouthMs = millis() + 70 + random(80);
}

/* ====================== texto: cortado en lineas ======================== */
static void wrapText() {
  s_lineCount = 0;
  uint16_t i  = 0;
  while (i < s_glyphCount && s_lineCount < MSG_MAX_LINES) {
    while (i < s_glyphCount && s_glyphs[i] == 0) i++;      /* saltar espacios */
    if (i >= s_glyphCount) break;

    uint16_t start     = i;
    uint16_t lastSpace = 0;
    bool     haveSpace = false;
    uint8_t  count     = 0;

    while (i < s_glyphCount && count < MSG_COLS) {
      if (s_glyphs[i] == 0) { lastSpace = i; haveSpace = true; }
      i++; count++;
    }
    uint16_t end = i;

    /* Si hemos partido una palabra por la mitad, retrocede al ultimo
     * espacio. Si la palabra sola ya no cabe, se corta y punto. */
    if (i < s_glyphCount && s_glyphs[i] != 0 && haveSpace && lastSpace > start) {
      end = lastSpace;
      i   = lastSpace;
    }

    /* quita espacios sobrantes al final de la linea */
    while (end > start && s_glyphs[end - 1] == 0) end--;

    s_lineStart[s_lineCount] = start;
    s_lineLen[s_lineCount]   = (uint8_t)(end - start);
    s_lineCount++;
  }
  s_pageCount = (uint8_t)((s_lineCount + MSG_LINES_PAGE - 1) / MSG_LINES_PAGE);
  if (s_pageCount == 0) s_pageCount = 1;
}

static void beginPage(uint8_t page) {
  s_page       = page;
  s_typed      = 0;
  s_pageDone   = false;
  s_pageGlyphs = 0;
  for (uint8_t l = 0; l < MSG_LINES_PAGE; l++) {
    uint8_t idx = page * MSG_LINES_PAGE + l;
    if (idx < s_lineCount) s_pageGlyphs += s_lineLen[idx];
  }
  s_nextCharMs = millis() + TYPE_CHAR_MS;
}

static void startMessage(const char *utf8, MsgPriority prio, FaceMood mood) {
  s_glyphCount = 0;
  size_t i = 0;
  while (utf8[i] && s_glyphCount < MSG_MAX_GLYPHS) {
    s_glyphs[s_glyphCount++] = fontDecodeUtf8(utf8, i);
  }
  wrapText();
  s_curPrio = prio;
  s_mood    = mood;
  s_moodUntil = 0;
  s_screen  = SCR_MESSAGE;
  s_mouth   = M_CLOSED;
  s_nextMouthMs = 0;
  beginPage(0);
}

static bool dequeueInto() {
  if (!s_qCount) return false;
  QueuedMsg &m = s_queue[s_qHead];
  s_qHead = (uint8_t)((s_qHead + 1) % MSG_QUEUE_LEN);
  s_qCount--;
  startMessage(m.text, m.prio, m.mood);
  return true;
}

static void finishMessage() {
  if (dequeueInto()) return;
  s_screen  = SCR_FACE;
  s_curPrio = PRIO_IDLE;
  s_mouth   = M_CLOSED;
  /* La expresion se queda un momento mas y luego vuelve a normal. */
  if (s_moodUntil == 0) s_moodUntil = millis() + 1200;
}

/** Pausa extra tras ciertos signos, para que suene natural. */
static uint32_t punctuationPause(uint16_t typedIndex) {
  /* typedIndex es el numero de glifos ya escritos en la pagina */
  uint16_t consumed = 0;
  for (uint8_t l = 0; l < MSG_LINES_PAGE; l++) {
    uint8_t idx = s_page * MSG_LINES_PAGE + l;
    if (idx >= s_lineCount) break;
    if (typedIndex <= consumed + s_lineLen[idx]) {
      uint16_t off = typedIndex - consumed;
      if (off == 0) return 0;
      uint16_t gi = s_lineStart[idx] + off - 1;
      uint8_t  g  = s_glyphs[gi];
      /* indices ASCII: '.'=14  ','=12  '!'=1  '?'=31 */
      if (g == 14) {
        /* Tres puntos seguidos: la pausa es mas larga. */
        if (gi >= 2 && s_glyphs[gi - 1] == 14 && s_glyphs[gi - 2] == 14)
          return TYPE_PAUSE_ELLIPSIS_MS;
        if (gi + 1 < s_glyphCount && s_glyphs[gi + 1] == 14) return 0;
        return TYPE_PAUSE_PERIOD_MS;
      }
      if (g == 12) return TYPE_PAUSE_COMMA_MS;
      if (g == 1 || g == 31) return TYPE_PAUSE_PERIOD_MS;
      return 0;
    }
    consumed += s_lineLen[idx];
  }
  return 0;
}

/* ====================== render ========================================== */
static void renderFace() {
  float closed = 0.0f;
  if (s_blinking) {
    uint32_t el = millis() - s_blinkStart;
    float t = (float)el / (float)BLINK_DURATION_MS;
    /* baja y sube: 0 -> 1 -> 0 */
    closed = (t < 0.5f) ? (t * 2.0f) : (2.0f - t * 2.0f);
    if (closed < 0) closed = 0;
    if (closed > 1) closed = 1;
  }

  int eh = EYE_H;
  if (s_mood == FACE_SURPRISE) eh = EYE_H + 5;
  if (s_mood == FACE_CURIOUS)  eh = EYE_H - 2;

  drawEye(EYE_L_CX, EYE_CY, EYE_W, eh, true,  closed);
  drawEye(EYE_R_CX, EYE_CY, EYE_W, eh, false, closed);
  drawIdleMouth();
}

static void renderMessage() {
  /* --- texto grande y grueso, escrito letra a letra ------------------- */
  uint16_t remaining = s_typed;
  for (uint8_t l = 0; l < MSG_LINES_PAGE; l++) {
    uint8_t idx = s_page * MSG_LINES_PAGE + l;
    if (idx >= s_lineCount) break;

    uint8_t show = s_lineLen[idx];
    if (remaining < show) show = (uint8_t)remaining;
    remaining -= show;

    if (show)
      drawTextCentered(&s_glyphs[s_lineStart[idx]], show,
                       (l == 0) ? MSG_LINE0_Y : MSG_LINE1_Y,
                       MSG_TEXT_SCALE, true);
    if (remaining == 0) break;
  }

  /* --- boca animada: parece que lo esta diciendo ---------------------- */
  if (!s_pageDone) drawMouth(s_mouth, MSG_MOUTH_CY);
  else             drawMouth(M_CLOSED, MSG_MOUTH_CY);

  /* --- indicador de pagina ------------------------------------------- */
  if (s_pageCount > 1) {
    for (uint8_t p = 0; p < s_pageCount && p < 8; p++) {
      int x = OLED_WIDTH - 6 - (s_pageCount - 1 - p) * 6;
      if (p == s_page) oledFillRect(x, 61, 4, 3, true);
      else             oledFillRect(x + 1, 62, 2, 1, true);
    }
  }
}

static void renderBoot() {
  if (s_boot[0][0]) drawStrCentered(s_boot[0], 6,  2, true);
  if (s_boot[1][0]) drawStrCentered(s_boot[1], 27, 2, true);
  if (s_boot[2][0]) drawStrCentered(s_boot[2], 48, 1, false);
}

/* ====================== API ============================================= */
void faceInit() {
  s_screen      = SCR_BOOT;
  s_mood        = FACE_NORMAL;
  s_nextFrameMs = 0;
  s_nextBlinkMs = millis() + BLINK_MIN_MS;
  memset(s_boot, 0, sizeof(s_boot));
}

void faceBootScreen(const char *l1, const char *l2, const char *l3) {
  s_screen = SCR_BOOT;
  memset(s_boot, 0, sizeof(s_boot));
  if (l1) strncpy(s_boot[0], l1, sizeof(s_boot[0]) - 1);
  if (l2) strncpy(s_boot[1], l2, sizeof(s_boot[1]) - 1);
  if (l3) strncpy(s_boot[2], l3, sizeof(s_boot[2]) - 1);
  s_nextFrameMs = 0;                 /* pintar ya */
}

void faceEndBoot() {
  if (s_screen == SCR_BOOT) s_screen = SCR_FACE;
}

bool faceSay(const char *utf8, MsgPriority prio, FaceMood mood) {
  if (!utf8 || !utf8[0]) return false;

  if (s_screen == SCR_MESSAGE) {
    if (prio > s_curPrio) {           /* lo urgente interrumpe */
      startMessage(utf8, prio, mood);
      return true;
    }
    if (s_qCount >= MSG_QUEUE_LEN) return false;
    uint8_t slot = (uint8_t)((s_qHead + s_qCount) % MSG_QUEUE_LEN);
    strncpy(s_queue[slot].text, utf8, sizeof(s_queue[slot].text) - 1);
    s_queue[slot].text[sizeof(s_queue[slot].text) - 1] = 0;
    s_queue[slot].prio = prio;
    s_queue[slot].mood = mood;
    s_qCount++;
    return true;
  }

  startMessage(utf8, prio, mood);
  return true;
}

void faceSetMood(FaceMood m, uint32_t holdMs) {
  s_mood      = m;
  s_moodUntil = holdMs ? (millis() + holdMs) : 0;
}

FaceMood faceMood()     { return s_mood; }
bool faceIsTalking()    { return s_screen == SCR_MESSAGE; }

void faceClearMessages() {
  s_qCount = 0;
  s_qHead  = 0;
  if (s_screen == SCR_MESSAGE) {
    s_screen  = SCR_FACE;
    s_curPrio = PRIO_IDLE;
  }
}

void faceSetGaze(float xNorm, float yNorm) {
  s_gazeX = constrain(xNorm, -1.0f, 1.0f);
  s_gazeY = constrain(yNorm, -1.0f, 1.0f);
}

void faceService() {
  uint32_t now = millis();

  /* --- avance del mensaje (independiente del ritmo de dibujo) --------- */
  if (s_screen == SCR_MESSAGE) {
    if (!s_pageDone) {
      if (now >= s_nextCharMs) {
        if (s_typed < s_pageGlyphs) {
          s_typed++;
          s_nextCharMs = now + TYPE_CHAR_MS + punctuationPause(s_typed);
        } else {
          s_pageDone = true;
          bool last  = (s_page + 1 >= s_pageCount);
          s_holdUntilMs = now + (last ? MSG_HOLD_MS : MSG_PAGE_GAP_MS);
        }
      }
      /* boca en movimiento solo mientras escribe */
      if (now >= s_nextMouthMs) nextMouthShape();
    } else if (now >= s_holdUntilMs) {
      if (s_page + 1 < s_pageCount) beginPage((uint8_t)(s_page + 1));
      else                          finishMessage();
    }
  }

  /* --- expresion temporal --------------------------------------------- */
  if (s_moodUntil && now >= s_moodUntil) {
    s_mood      = FACE_NORMAL;
    s_moodUntil = 0;
  }

  /* --- parpadeo -------------------------------------------------------- */
  if (s_screen == SCR_FACE) {
    if (!s_blinking && now >= s_nextBlinkMs) {
      s_blinking   = true;
      s_blinkStart = now;
    }
    if (s_blinking && now - s_blinkStart >= BLINK_DURATION_MS) {
      s_blinking    = false;
      s_nextBlinkMs = now + BLINK_MIN_MS + random(BLINK_MAX_MS - BLINK_MIN_MS);
    }
  }

  /* --- dibujo a ritmo fijo -------------------------------------------- */
  if (now >= s_nextFrameMs) {
    s_nextFrameMs = now + OLED_FRAME_MS;

    /* suavizado de la mirada: los ojos siguen al cuello sin saltos */
    s_gazeXCur += (s_gazeX - s_gazeXCur) * 0.25f;
    s_gazeYCur += (s_gazeY - s_gazeYCur) * 0.25f;

    if (oledPresent()) {
      oledBeginFrame();
      switch (s_screen) {
        case SCR_BOOT:    renderBoot();    break;
        case SCR_MESSAGE: renderMessage(); break;
        default:          renderFace();    break;
      }
      oledEndFrame();
    }
  }

  /* Vaciado parcial: como mucho un par de paginas por vuelta. */
  oledFlush();
}
