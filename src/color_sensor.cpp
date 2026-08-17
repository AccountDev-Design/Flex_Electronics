#include "color_sensor.h"
#include <Wire.h>

/* ------------------------------------------------------- registros ------ */
#define TCS_CMD          0x80
#define TCS_CMD_AUTOINC  0x20      /* auto-incremento para lectura en bloque */
#define TCS_REG_ENABLE   0x00
#define TCS_REG_ATIME    0x01
#define TCS_REG_CONTROL  0x0F
#define TCS_REG_ID       0x12
#define TCS_REG_STATUS   0x13
#define TCS_REG_CDATAL   0x14

#define TCS_ENABLE_PON   0x01
#define TCS_ENABLE_AEN   0x02
#define TCS_STATUS_AVALID 0x01

/* ATIME 0xC0 -> (256-192)*2.4 = 153.6 ms de integracion */
#define TCS_ATIME_VALUE  0xC0
#define TCS_GAIN_4X      0x01

/* Compensacion de la respuesta espectral del sensor. El TCS34725 no ve los
 * tres canales con la misma sensibilidad; estos factores lo enderezan.
 * Ajustables si tu modulo tiene otro filtro. */
#ifndef TCS_TRIM_R
#define TCS_TRIM_R 1.00f
#endif
#ifndef TCS_TRIM_G
#define TCS_TRIM_G 0.88f
#endif
#ifndef TCS_TRIM_B
#define TCS_TRIM_B 1.18f
#endif

/* ----------------------------------------------------------- estado ----- */
enum ColorPhase : uint8_t {
  CP_IDLE = 0,
  CP_LED_WARMUP,
  CP_INTEGRATING,
  CP_COOLDOWN
};

static ColorPhase s_phase   = CP_IDLE;
static uint32_t   s_phaseMs = 0;
static uint32_t   s_lastAutoMs = 0;
static bool       s_requested  = false;
static bool       s_present    = false;
static uint8_t    s_failStreak = 0;

static ColorName  s_color   = COL_UNKNOWN;
static float      s_conf    = 0.0f;
static uint16_t   s_r, s_g, s_b, s_c;

/* ------------------------------------------------------------- I2C ------ */
static bool tcsWrite8(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(TCS_I2C_ADDR);
  Wire.write(TCS_CMD | reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static bool tcsRead8(uint8_t reg, uint8_t &out) {
  Wire.beginTransmission(TCS_I2C_ADDR);
  Wire.write(TCS_CMD | reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TCS_I2C_ADDR, (uint8_t)1) != 1) return false;
  out = Wire.read();
  return true;
}

/* Lee C, R, G, B de golpe (8 bytes, auto-incremento). */
static bool tcsReadColors(uint16_t &c, uint16_t &r, uint16_t &g, uint16_t &b) {
  Wire.beginTransmission(TCS_I2C_ADDR);
  Wire.write(TCS_CMD | TCS_CMD_AUTOINC | TCS_REG_CDATAL);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TCS_I2C_ADDR, (uint8_t)8) != 8) return false;

  uint8_t d[8];
  for (uint8_t i = 0; i < 8; i++) d[i] = Wire.read();
  c = (uint16_t)d[1] << 8 | d[0];
  r = (uint16_t)d[3] << 8 | d[2];
  g = (uint16_t)d[5] << 8 | d[4];
  b = (uint16_t)d[7] << 8 | d[6];
  return true;
}

static void ledOn(bool on)  { digitalWrite(TCS_LED_PIN, on ? HIGH : LOW); }

/* ------------------------------------------------- clasificacion -------- */
/**
 * Clasifica en la lista corta y util de colores que pidio el usuario.
 * No se inventan nombres exoticos: si no esta claro, COL_UNKNOWN.
 */
static ColorName classify(uint16_t r, uint16_t g, uint16_t b, uint16_t c,
                          float &confOut) {
  confOut = 0.0f;

  if (c < COLOR_MIN_CLEAR) {
    /* Muy poca luz reflejada: o esta a oscuras o la superficie es negra. */
    confOut = (c < COLOR_MIN_CLEAR / 3) ? 0.55f : 0.30f;
    return (c < COLOR_MIN_CLEAR / 3) ? COL_BLACK : COL_UNKNOWN;
  }

  /* Normaliza por el canal Clear y aplica el trim espectral. */
  float fr = (r * TCS_TRIM_R) / (float)c;
  float fg = (g * TCS_TRIM_G) / (float)c;
  float fb = (b * TCS_TRIM_B) / (float)c;

  float mx = fmaxf(fr, fmaxf(fg, fb));
  float mn = fminf(fr, fminf(fg, fb));
  if (mx <= 0.0001f) { confOut = 0.2f; return COL_UNKNOWN; }

  float sat = (mx - mn) / mx;
  float val = mx;

  /* --- acromaticos ---------------------------------------------------- */
  if (sat < 0.13f) {
    confOut = 0.45f + (0.13f - sat) * 3.0f;
    if (confOut > 0.9f) confOut = 0.9f;
    if (val > 0.42f) return COL_WHITE;
    if (val > 0.20f) return COL_GRAY;
    return COL_BLACK;
  }

  /* --- tono ------------------------------------------------------------ */
  float h;
  float d = mx - mn;
  if      (mx == fr) h = 60.0f * fmodf(((fg - fb) / d), 6.0f);
  else if (mx == fg) h = 60.0f * (((fb - fr) / d) + 2.0f);
  else               h = 60.0f * (((fr - fg) / d) + 4.0f);
  if (h < 0) h += 360.0f;

  /* Confianza: cuanto mas saturado, mas seguros estamos. */
  confOut = 0.40f + sat * 0.55f;
  if (confOut > 0.95f) confOut = 0.95f;

  if (h < 14.0f  || h >= 340.0f) return COL_RED;
  if (h < 42.0f)                 return COL_ORANGE;
  if (h < 70.0f)                 return COL_YELLOW;
  if (h < 165.0f)                return COL_GREEN;
  if (h < 255.0f)                return COL_BLUE;
  if (h < 290.0f)                return COL_PURPLE;
  /* 290..340: magentas/rosas -> los mandamos a rojo antes que inventar. */
  confOut *= 0.8f;
  return COL_RED;
}

/* ------------------------------------------------------------- API ------ */
bool colorInit() {
  pinMode(TCS_LED_PIN, OUTPUT);
  ledOn(false);

  uint8_t id = 0;
  if (!tcsRead8(TCS_REG_ID, id)) {
    LOGW("TCS34725 no responde en 0x%02X", TCS_I2C_ADDR);
    s_present = false;
    return false;
  }
  if (id != 0x44 && id != 0x4D && id != 0x10) {
    LOGW("TCS34725: ID inesperado 0x%02X (sigo igualmente)", id);
  }

  bool ok = true;
  ok &= tcsWrite8(TCS_REG_ATIME,   TCS_ATIME_VALUE);
  ok &= tcsWrite8(TCS_REG_CONTROL, TCS_GAIN_4X);
  ok &= tcsWrite8(TCS_REG_ENABLE,  TCS_ENABLE_PON);
  delayMicroseconds(3000);                       /* 3 ms exige el datasheet */
  ok &= tcsWrite8(TCS_REG_ENABLE,  TCS_ENABLE_PON | TCS_ENABLE_AEN);

  s_present = ok;
  if (ok) LOGI("TCS34725 listo (id=0x%02X)", id);
  return ok;
}

void colorRequest() { s_requested = true; }
bool colorBusy()    { return s_phase != CP_IDLE; }

void colorService() {
  if (!s_present) return;
  uint32_t now = millis();

  switch (s_phase) {

    case CP_IDLE: {
      bool auto_due = (now - s_lastAutoMs) >= COLOR_AUTO_PERIOD_MS;
      if (s_requested || auto_due) {
        s_requested = false;
        s_lastAutoMs = now;
        ledOn(true);                 /* LED solo mientras se mide */
        s_phase   = CP_LED_WARMUP;
        s_phaseMs = now;
      }
      break;
    }

    case CP_LED_WARMUP:
      if (now - s_phaseMs >= COLOR_LED_WARMUP_MS) {
        s_phase   = CP_INTEGRATING;
        s_phaseMs = now;
      }
      break;

    case CP_INTEGRATING: {
      /* Se espera una integracion completa CON el LED ya encendido para que
       * la medida no mezcle luz de antes y de despues. */
      if (now - s_phaseMs < COLOR_INTEGRATION_MS) break;

      uint16_t c, r, g, b;
      if (tcsReadColors(c, r, g, b)) {
        s_c = c; s_r = r; s_g = g; s_b = b;
        float conf;
        s_color = classify(r, g, b, c, conf);
        s_conf  = conf;
        s_failStreak = 0;
      } else {
        if (s_failStreak < 255) s_failStreak++;
        if (s_failStreak >= 4) {
          /* Se marca desconocido pero NO se para el robot. */
          s_color = COL_UNKNOWN;
          s_conf  = 0.0f;
        }
      }
      ledOn(false);
      s_phase   = CP_COOLDOWN;
      s_phaseMs = now;
      break;
    }

    case CP_COOLDOWN:
      if (now - s_phaseMs >= 40) s_phase = CP_IDLE;
      break;
  }
}

ColorName colorLast()       { return s_color; }
float     colorConfidence() { return s_conf;  }
bool      colorHealthy()    { return s_present && s_failStreak < 4; }

void colorRaw(uint16_t &r, uint16_t &g, uint16_t &b, uint16_t &c) {
  r = s_r; g = s_g; b = s_b; c = s_c;
}
