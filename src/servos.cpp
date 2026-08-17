#include "servos.h"
#include "hal_pwm.h"

/* Consigna y posicion real, en grados y con decimales para que el
 * suavizado no se quede atascado por redondeo. */
static float    s_panTarget  = PAN_CENTER_DEG;
static float    s_tiltTarget = TILT_CENTER_DEG;
static float    s_panCur     = PAN_CENTER_DEG;
static float    s_tiltCur    = TILT_CENTER_DEG;

/* Ultimo valor escrito al hardware: evita reescribir y provocar jitter. */
static float    s_panWritten  = -999;
static float    s_tiltWritten = -999;

/* Joystick */
static float    s_joyX = 0, s_joyY = 0;
static uint32_t s_joyMs = 0;
static uint32_t s_userMs = 0;        /* ultima intervencion del usuario */

static uint32_t s_lastMs = 0;
static bool     s_ready  = false;

/* ------------------------------------------------------------ utilidades -*/

static uint32_t degToDuty(float deg) {
  float us = SERVO_US_MIN + (deg / 180.0f) * (SERVO_US_MAX - SERVO_US_MIN);
  if (us < SERVO_US_MIN) us = SERVO_US_MIN;
  if (us > SERVO_US_MAX) us = SERVO_US_MAX;
  /* periodo 20000 us a SERVO_PWM_BITS de resolucion */
  return (uint32_t)((us / 20000.0f) * SERVO_PWM_MAX + 0.5f);
}

static void writeServos() {
  if (!s_ready) return;

  /* Banda muerta: si el cambio es menor que el jitter del servo, no se
   * reescribe el PWM. Esto elimina la vibracion tipica del SG90. */
  if (fabsf(s_panCur - s_panWritten) >= NECK_JITTER_DEADBAND) {
    float d = NECK_PAN_INVERT ? (180.0f - s_panCur) : s_panCur;
    pwmWrite(SERVO_PAN_PIN, LEDC_CH_SERVO_PAN, degToDuty(d));
    s_panWritten = s_panCur;
  }
  if (fabsf(s_tiltCur - s_tiltWritten) >= NECK_JITTER_DEADBAND) {
    float d = NECK_TILT_INVERT ? (180.0f - s_tiltCur) : s_tiltCur;
    pwmWrite(SERVO_TILT_PIN, LEDC_CH_SERVO_TILT, degToDuty(d));
    s_tiltWritten = s_tiltCur;
  }
}

/** Zona muerta + escalado proporcional. Devuelve -1.0 .. +1.0 */
static float deadzoneScale(float v) {
  float a = fabsf(v);
  if (a <= JOY_DEADZONE) return 0.0f;
  float s = (a - JOY_DEADZONE) / (100.0f - JOY_DEADZONE);
  if (s > 1.0f) s = 1.0f;
  return (v < 0) ? -s : s;
}

/* ------------------------------------------------------------------ API --*/

void servosInit() {
  bool ok = true;
  ok &= pwmAttach(SERVO_PAN_PIN,  LEDC_CH_SERVO_PAN,
                  SERVO_PWM_FREQ_HZ, SERVO_PWM_BITS);
  ok &= pwmAttach(SERVO_TILT_PIN, LEDC_CH_SERVO_TILT,
                  SERVO_PWM_FREQ_HZ, SERVO_PWM_BITS);
  if (!ok) LOGE("LEDC: fallo al configurar los servos");

  s_ready   = true;
  s_lastMs  = millis();

  /* Arranque centrado. La posicion fisica real al encender es desconocida,
   * asi que el servo ira al centro a su propia velocidad; a partir de ahi
   * ya mandamos nosotros y todo movimiento pasa por el limitador. */
  s_panCur = s_panTarget  = PAN_CENTER_DEG;
  s_tiltCur = s_tiltTarget = TILT_CENTER_DEG;
  writeServos();

  LOGI("Servos listos (pan=%d tilt=%d)", SERVO_PAN_PIN, SERVO_TILT_PIN);
}

void servosSetJoystick(int x, int y) {
  s_joyX   = constrain(x, -100, 100);
  s_joyY   = constrain(y, -100, 100);
  s_joyMs  = millis();
  /* Solo cuenta como "intervencion" si de verdad salio de la zona muerta,
   * para que un roce no le robe el cuello a la IA. */
  if (deadzoneScale(s_joyX) != 0.0f || deadzoneScale(s_joyY) != 0.0f) {
    s_userMs = s_joyMs;
  }
}

void servosReleaseJoystick() {
  s_joyX = s_joyY = 0;
  /* No se toca s_userMs: la ventana de prioridad sigue corriendo para que
   * la IA no le arranque el cuello de las manos justo al soltar. */
}

bool servosUserHasControl() {
  return (millis() - s_userMs) < NECK_USER_PRIORITY_MS;
}

bool servosAutoTarget(int panDeg, int tiltDeg) {
  if (servosUserHasControl()) return false;
  s_panTarget  = constrain(panDeg,  PAN_MIN_DEG,  PAN_MAX_DEG);
  s_tiltTarget = constrain(tiltDeg, TILT_MIN_DEG, TILT_MAX_DEG);
  return true;
}

void servosCenter(bool force) {
  if (!force && servosUserHasControl()) return;
  if (force) s_userMs = 0;              /* el usuario cede el control */
  s_panTarget  = PAN_CENTER_DEG;
  s_tiltTarget = TILT_CENTER_DEG;
}

void servosService() {
  uint32_t now = millis();
  uint32_t dtMs = now - s_lastMs;
  if (dtMs == 0) return;
  s_lastMs = now;
  if (dtMs > 100) dtMs = 100;
  float dt = dtMs / 1000.0f;

  /* --- 1. Joystick: control por VELOCIDAD, proporcional en los dos ejes -- */
  bool joyFresh = (now - s_joyMs) < JOY_TIMEOUT_MS;
  if (joyFresh) {
    float sx = deadzoneScale(s_joyX);
    float sy = deadzoneScale(s_joyY);

    if (sx != 0.0f || sy != 0.0f) {
      /* Los dos ejes se integran a la vez -> las diagonales mueven
       * los dos servos simultaneamente, que es justo lo que se pedia. */
      s_panTarget  += sx * JOY_MAX_RATE_DPS * dt;
      s_tiltTarget += sy * JOY_MAX_RATE_DPS * dt;

      /* Limites mecanicos: el cuello jamas intenta pasarse de rango. */
      s_panTarget  = constrain(s_panTarget,  (float)PAN_MIN_DEG,  (float)PAN_MAX_DEG);
      s_tiltTarget = constrain(s_tiltTarget, (float)TILT_MIN_DEG, (float)TILT_MAX_DEG);
    }
    /* En el centro (dentro de la zona muerta) el cuello mantiene su
     * posicion actual: no se mueve ni vuelve solo al centro. */
  } else if (s_joyX != 0.0f || s_joyY != 0.0f) {
    /* Se perdio el contacto con el navegador: para el cuello. */
    s_joyX = s_joyY = 0;
  }

  /* --- 2. Suavizado: limitador de velocidad hacia la consigna ----------- */
  float maxRate = servosUserHasControl() ? NECK_SLEW_DPS : NECK_AUTO_SLEW_DPS;
  float step    = maxRate * dt;

  float dp = s_panTarget - s_panCur;
  if (fabsf(dp) <= step) s_panCur = s_panTarget;
  else                   s_panCur += (dp > 0 ? step : -step);

  float dtl = s_tiltTarget - s_tiltCur;
  if (fabsf(dtl) <= step) s_tiltCur = s_tiltTarget;
  else                    s_tiltCur += (dtl > 0 ? step : -step);

  /* Doble red de seguridad por si alguien toco las variables. */
  s_panCur  = constrain(s_panCur,  (float)PAN_MIN_DEG,  (float)PAN_MAX_DEG);
  s_tiltCur = constrain(s_tiltCur, (float)TILT_MIN_DEG, (float)TILT_MAX_DEG);

  writeServos();
}

bool servosAtTarget(float tolDeg) {
  return fabsf(s_panTarget - s_panCur)  <= tolDeg &&
         fabsf(s_tiltTarget - s_tiltCur) <= tolDeg;
}

int servosPanDeg()     { return (int)lroundf(s_panCur);     }
int servosTiltDeg()    { return (int)lroundf(s_tiltCur);    }
int servosPanTarget()  { return (int)lroundf(s_panTarget);  }
int servosTiltTarget() { return (int)lroundf(s_tiltTarget); }

float servosPanNorm() {
  float half = (PAN_MAX_DEG - PAN_MIN_DEG) / 2.0f;
  return constrain((s_panCur - PAN_CENTER_DEG) / half, -1.0f, 1.0f);
}

float servosTiltNorm() {
  float half = (TILT_MAX_DEG - TILT_MIN_DEG) / 2.0f;
  return constrain((s_tiltCur - TILT_CENTER_DEG) / half, -1.0f, 1.0f);
}
