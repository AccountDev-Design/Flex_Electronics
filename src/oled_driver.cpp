#include "oled_driver.h"
#include <Wire.h>
#include <Preferences.h>

#define OLED_PAGES   (OLED_HEIGHT / 8)
#define FB_SIZE      (OLED_WIDTH * OLED_PAGES)

static uint8_t  s_fb[FB_SIZE];
static uint8_t  s_shadow[FB_SIZE];       /* fotograma anterior */
static bool     s_inFrame   = false;
static uint8_t  s_dirty     = 0;         /* un bit por pagina */
static uint8_t  s_nextPage  = 0;         /* reparto round-robin */
static uint8_t  s_addr      = 0;
static uint8_t  s_ctrl      = OLED_CTRL_SH1106;
static uint8_t  s_colOffset = 2;
static bool     s_present   = false;
static size_t   s_chunk     = 32;

/* ---------------------------------------------------------------- I2C ---*/
static void cmd(uint8_t c) {
  Wire.beginTransmission(s_addr);
  Wire.write(0x00);              /* Co=0, D/C=0 -> comando */
  Wire.write(c);
  Wire.endTransmission();
}

static void cmdList(const uint8_t *list, uint8_t n) {
  for (uint8_t i = 0; i < n; i++) cmd(list[i]);
}

static bool i2cProbe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

/* ------------------------------------------------------ inicializacion --*/
static const uint8_t INIT_SH1106[] = {
  0xAE,             /* display off                */
  0xD5, 0x80,       /* clock                      */
  0xA8, 0x3F,       /* multiplex 1/64             */
  0xD3, 0x00,       /* display offset             */
  0x40,             /* start line 0               */
  0xAD, 0x8B,       /* DC-DC on                   */
  0x32,             /* pump 8.0 V                 */
  0xA1,             /* segment remap              */
  0xC8,             /* COM scan descendente       */
  0xDA, 0x12,       /* COM pins                   */
  0x81, 0x80,       /* contraste                  */
  0xD9, 0x1F,       /* precarga                   */
  0xDB, 0x40,       /* VCOM                       */
  0x20, 0x02,       /* modo pagina                */
  0xA4,             /* seguir la RAM              */
  0xA6,             /* no invertido               */
  0xAF              /* display on                 */
};

static const uint8_t INIT_SSD1306[] = {
  0xAE,
  0xD5, 0x80,
  0xA8, 0x3F,
  0xD3, 0x00,
  0x40,
  0x8D, 0x14,       /* charge pump on             */
  0x20, 0x02,       /* modo pagina                */
  0xA1,
  0xC8,
  0xDA, 0x12,
  0x81, 0xCF,
  0xD9, 0xF1,
  0xDB, 0x40,
  0xA4,
  0xA6,
  0xAF
};

static void applyController(uint8_t ctrl) {
  s_ctrl = (ctrl == OLED_CTRL_SSD1306) ? OLED_CTRL_SSD1306 : OLED_CTRL_SH1106;
  /* El SH1106 tiene 132 columnas de RAM y solo se ven 128: hay que
   * desplazar 2 o el dibujo sale corrido. El SSD1306 no lo necesita. */
  s_colOffset = (s_ctrl == OLED_CTRL_SH1106) ? 2 : 0;

  if (s_ctrl == OLED_CTRL_SH1106) cmdList(INIT_SH1106, sizeof(INIT_SH1106));
  else                            cmdList(INIT_SSD1306, sizeof(INIT_SSD1306));
}

bool oledInit() {
  memset(s_fb, 0, FB_SIZE);
  s_dirty = 0xFF;

  /* Un buffer de Wire mas grande deja mandar una pagina entera de una vez. */
  size_t got = Wire.setBufferSize(160);
  s_chunk = (got >= 160) ? 128 : 32;

  /* --- autodeteccion de la direccion --- */
  const uint8_t candidates[] = { 0x3C, 0x3D };
  s_addr = 0;
  for (uint8_t i = 0; i < sizeof(candidates); i++) {
    if (i2cProbe(candidates[i])) { s_addr = candidates[i]; break; }
  }
  if (!s_addr) {
    LOGW("OLED no encontrada en 0x3C ni 0x3D");
    s_present = false;
    return false;
  }

  /* --- controlador: config de compilacion o el guardado en NVS --- */
  uint8_t ctrl = OLED_CTRL_SH1106;
#if OLED_CONTROLLER == 2
  ctrl = OLED_CTRL_SSD1306;
#elif OLED_CONTROLLER == 1
  ctrl = OLED_CTRL_SH1106;
#else
  {
    /* En modo auto se respeta lo que el usuario dejo elegido desde la web.
     * Por defecto SH1106, que es lo habitual en los paneles de 1.3". */
    Preferences p;
    if (p.begin("robotia", true)) {
      ctrl = p.getUChar("oledctrl", OLED_CTRL_SH1106);
      p.end();
    }
  }
#endif

  applyController(ctrl);
  s_present = true;

  oledClear();
  oledFlushAll();

  LOGI("OLED lista en 0x%02X (%s)", s_addr,
       s_ctrl == OLED_CTRL_SH1106 ? "SH1106" : "SSD1306");
  return true;
}

void oledSetController(uint8_t ctrl) {
  if (!s_present) return;
  applyController(ctrl);
  Preferences p;
  if (p.begin("robotia", false)) {
    p.putUChar("oledctrl", s_ctrl);
    p.end();
  }
  s_dirty = 0xFF;
}

bool    oledPresent()    { return s_present; }
uint8_t oledAddress()    { return s_addr;    }
uint8_t oledController() { return s_ctrl;    }

/* -------------------------------------------------------------- dibujo --*/
static inline void markDirty(int y0, int y1) {
  if (s_inFrame) return;                 /* lo decide oledEndFrame() */
  if (y0 < 0) y0 = 0;
  if (y1 > OLED_HEIGHT - 1) y1 = OLED_HEIGHT - 1;
  if (y0 > y1) return;
  for (int p = y0 / 8; p <= y1 / 8; p++) s_dirty |= (uint8_t)(1 << p);
}

void oledClear() {
  memset(s_fb, 0, FB_SIZE);
  s_dirty = 0xFF;
}

void oledFillAll(bool on) {
  memset(s_fb, on ? 0xFF : 0x00, FB_SIZE);
  s_dirty = 0xFF;
}

void oledPixel(int x, int y, bool on) {
  if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) return;
  uint16_t idx  = (uint16_t)(y >> 3) * OLED_WIDTH + x;
  uint8_t  mask = (uint8_t)(1 << (y & 7));
  uint8_t  prev = s_fb[idx];
  if (on) s_fb[idx] |= mask; else s_fb[idx] &= (uint8_t)~mask;
  if (s_fb[idx] != prev) s_dirty |= (uint8_t)(1 << (y >> 3));
}

void oledHLine(int x, int y, int w, bool on) {
  if (y < 0 || y >= OLED_HEIGHT) return;
  if (w < 0) { x += w; w = -w; }
  for (int i = 0; i < w; i++) oledPixel(x + i, y, on);
}

void oledVLine(int x, int y, int h, bool on) {
  if (x < 0 || x >= OLED_WIDTH) return;
  if (h < 0) { y += h; h = -h; }
  for (int i = 0; i < h; i++) oledPixel(x, y + i, on);
}

void oledLine(int x0, int y0, int x1, int y1, bool on) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    oledPixel(x0, y0, on);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void oledRect(int x, int y, int w, int h, bool on) {
  if (w <= 0 || h <= 0) return;
  oledHLine(x, y, w, on);
  oledHLine(x, y + h - 1, w, on);
  oledVLine(x, y, h, on);
  oledVLine(x + w - 1, y, h, on);
}

void oledFillRect(int x, int y, int w, int h, bool on) {
  if (w <= 0 || h <= 0) return;
  /* Recorte antes de tocar nada, para no salirse del buffer. */
  int x0 = max(0, x), x1 = min(OLED_WIDTH  - 1, x + w - 1);
  int y0 = max(0, y), y1 = min(OLED_HEIGHT - 1, y + h - 1);
  if (x0 > x1 || y0 > y1) return;

  for (int py = y0 / 8; py <= y1 / 8; py++) {
    int  bandTop = py * 8, bandBot = bandTop + 7;
    int  ta = max(y0, bandTop), tb = min(y1, bandBot);
    uint8_t mask = 0;
    for (int b = ta - bandTop; b <= tb - bandTop; b++) mask |= (uint8_t)(1 << b);

    uint8_t *row = &s_fb[py * OLED_WIDTH];
    for (int px = x0; px <= x1; px++) {
      if (on) row[px] |= mask; else row[px] &= (uint8_t)~mask;
    }
    s_dirty |= (uint8_t)(1 << py);
  }
}

void oledCircle(int cx, int cy, int r, bool on) {
  if (r <= 0) { oledPixel(cx, cy, on); return; }
  int x = -r, y = 0, err = 2 - 2 * r;
  do {
    oledPixel(cx - x, cy + y, on);
    oledPixel(cx - y, cy - x, on);
    oledPixel(cx + x, cy - y, on);
    oledPixel(cx + y, cy + x, on);
    r = err;
    if (r <= y) err += ++y * 2 + 1;
    if (r > x || err > y) err += ++x * 2 + 1;
  } while (x < 0);
}

void oledFillCircle(int cx, int cy, int r, bool on) {
  if (r <= 0) { oledPixel(cx, cy, on); return; }
  for (int dy = -r; dy <= r; dy++) {
    int dx = (int)(sqrtf((float)(r * r - dy * dy)) + 0.5f);
    oledHLine(cx - dx, cy + dy, 2 * dx + 1, on);
  }
}

void oledEllipse(int cx, int cy, int rx, int ry, bool on) {
  if (rx <= 0 || ry <= 0) return;
  /* Muestreo por columnas: mas que suficiente para 128x64. */
  for (int dx = -rx; dx <= rx; dx++) {
    float k = 1.0f - (float)(dx * dx) / (float)(rx * rx);
    if (k < 0) k = 0;
    int dy = (int)(ry * sqrtf(k) + 0.5f);
    oledPixel(cx + dx, cy + dy, on);
    oledPixel(cx + dx, cy - dy, on);
  }
  for (int dy = -ry; dy <= ry; dy++) {
    float k = 1.0f - (float)(dy * dy) / (float)(ry * ry);
    if (k < 0) k = 0;
    int dx = (int)(rx * sqrtf(k) + 0.5f);
    oledPixel(cx + dx, cy + dy, on);
    oledPixel(cx - dx, cy + dy, on);
  }
}

void oledFillEllipse(int cx, int cy, int rx, int ry, bool on) {
  if (rx <= 0 || ry <= 0) return;
  for (int dy = -ry; dy <= ry; dy++) {
    float k = 1.0f - (float)(dy * dy) / (float)(ry * ry);
    if (k < 0) k = 0;
    int dx = (int)(rx * sqrtf(k) + 0.5f);
    oledHLine(cx - dx, cy + dy, 2 * dx + 1, on);
  }
}

void oledRoundRect(int x, int y, int w, int h, int r, bool on) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  oledHLine(x + r, y, w - 2 * r, on);
  oledHLine(x + r, y + h - 1, w - 2 * r, on);
  oledVLine(x, y + r, h - 2 * r, on);
  oledVLine(x + w - 1, y + r, h - 2 * r, on);
  if (r <= 0) return;
  for (int i = 0; i <= r; i++) {
    int dy = (int)(sqrtf((float)(r * r - i * i)) + 0.5f);
    oledPixel(x + r - i,         y + r - dy,         on);
    oledPixel(x + w - 1 - r + i, y + r - dy,         on);
    oledPixel(x + r - i,         y + h - 1 - r + dy, on);
    oledPixel(x + w - 1 - r + i, y + h - 1 - r + dy, on);
  }
}

void oledFillRoundRect(int x, int y, int w, int h, int r, bool on) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  oledFillRect(x, y + r, w, h - 2 * r, on);
  for (int i = 0; i < r; i++) {
    int dx = r - (int)(sqrtf((float)(r * r - (r - i) * (r - i))) + 0.5f);
    oledHLine(x + dx, y + i,             w - 2 * dx, on);
    oledHLine(x + dx, y + h - 1 - i,     w - 2 * dx, on);
  }
}

/* --------------------------------------------------------------- texto --*/
int oledCharAdvance(uint8_t scale, bool bold) {
  /* La negrita NO consume ancho extra: la copia desplazada 1 px cae dentro
   * del hueco de separacion. Asi caben 10 caracteres por linea a escala 2
   * y siguen viendose gruesos. (Con escala 1 no uses negrita.) */
  (void)bold;
  return (FONT_W * scale) + scale;
}

int oledTextHeight(uint8_t scale) { return FONT_H * scale; }

static void drawGlyphRaw(int x, int y, uint8_t glyph,
                         uint8_t scale, bool on) {
  if (glyph >= GLYPH_COUNT) glyph = 0;
  for (uint8_t col = 0; col < FONT_W; col++) {
    uint8_t bits = pgm_read_byte(&FONT5X7[glyph][col]);
    if (!bits) continue;
    for (uint8_t row = 0; row < 8; row++) {
      if (!(bits & (1 << row))) continue;
      if (scale == 1) oledPixel(x + col, y + row, on);
      else oledFillRect(x + col * scale, y + row * scale, scale, scale, on);
    }
  }
}

int oledGlyph(int x, int y, uint8_t glyph, uint8_t scale, bool bold, bool on) {
  drawGlyphRaw(x, y, glyph, scale, on);
  /* Negrita: se repinta desplazado 1 px. Sobre una pantalla tan pequena
   * es la diferencia entre "se lee" y "no se lee". */
  if (bold) drawGlyphRaw(x + 1, y, glyph, scale, on);
  return oledCharAdvance(scale, bold);
}

int oledText(int x, int y, const char *utf8, uint8_t scale, bool bold, bool on) {
  size_t i = 0;
  int    cx = x;
  while (utf8[i]) {
    uint8_t g = fontDecodeUtf8(utf8, i);
    cx += oledGlyph(cx, y, g, scale, bold, on);
  }
  return cx - x;
}

int oledTextWidth(const char *utf8, uint8_t scale, bool bold) {
  size_t i = 0;
  int    n = 0;
  while (utf8[i]) { fontDecodeUtf8(utf8, i); n++; }
  return n * oledCharAdvance(scale, bold);
}

/* ------------------------------------------------------------ refresco --*/
static void sendPage(uint8_t page) {
  cmd((uint8_t)(0xB0 | page));                        /* pagina           */
  cmd((uint8_t)(0x00 | (s_colOffset & 0x0F)));        /* columna baja     */
  cmd((uint8_t)(0x10 | (s_colOffset >> 4)));          /* columna alta     */

  const uint8_t *src = &s_fb[page * OLED_WIDTH];
  size_t sent = 0;
  while (sent < OLED_WIDTH) {
    size_t n = OLED_WIDTH - sent;
    if (n > s_chunk) n = s_chunk;
    Wire.beginTransmission(s_addr);
    Wire.write(0x40);                                 /* siguen datos     */
    Wire.write(src + sent, n);
    Wire.endTransmission();
    sent += n;
  }
}

void oledBeginFrame() {
  memcpy(s_shadow, s_fb, FB_SIZE);
  memset(s_fb, 0, FB_SIZE);
  s_inFrame = true;
}

void oledEndFrame() {
  s_inFrame = false;
  for (uint8_t p = 0; p < OLED_PAGES; p++) {
    if (memcmp(&s_fb[p * OLED_WIDTH], &s_shadow[p * OLED_WIDTH], OLED_WIDTH)) {
      s_dirty |= (uint8_t)(1 << p);
    }
  }
}

void oledFlush() {
  if (!s_present || !s_dirty) return;

  /* Como mucho N paginas por llamada: el resto se manda en las siguientes
   * vueltas de loop(). Asi la OLED nunca acapara la CPU. */
  uint8_t sent = 0;
  for (uint8_t i = 0; i < OLED_PAGES && sent < OLED_MAX_PAGES_PER_FLUSH; i++) {
    uint8_t p = (uint8_t)((s_nextPage + i) % OLED_PAGES);
    if (s_dirty & (1 << p)) {
      sendPage(p);
      s_dirty &= (uint8_t)~(1 << p);
      sent++;
      s_nextPage = (uint8_t)((p + 1) % OLED_PAGES);
    }
  }
}

void oledFlushAll() {
  if (!s_present) return;
  for (uint8_t p = 0; p < OLED_PAGES; p++) sendPage(p);
  s_dirty = 0;
}

bool oledHasDirty() { return s_dirty != 0; }
