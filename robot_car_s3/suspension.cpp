#include "suspension.h"

#include <Wire.h>
/* Unica dependencia externa del proyecto. Requiere >= 2.4.0: es la version
 * en la que begin() devuelve bool y setPWM() devuelve el resultado del I2C,
 * que es justo lo que se comprueba aqui. Con una anterior no compila, y es
 * mejor que no compile a que falle en silencio. */
#include <Adafruit_PWMServoDriver.h>

static Adafruit_PWMServoDriver s_pca(PCA9685_ADDR, Wire);

static ServoCal  s_cal[SUSP_SERVO_COUNT];        /* solo se escribe al iniciar */

/* Las consignas las escribe la tarea del servidor web y las lee loop();
 * las posiciones y los pulsos van al reves. Son valores sueltos de 32 o 16
 * bits, sin ninguna invariante entre ellos: cada rueda se calcula sola, asi
 * que volatile basta y no hace falta un cerrojo. Lo peor que puede pasar es
 * que una rueda arranque su rampa 20 ms despues que su companera. */
static volatile float    s_target[SUSP_SERVO_COUNT];
static volatile float    s_current[SUSP_SERVO_COUNT];
static volatile uint16_t s_lastUs[SUSP_SERVO_COUNT];

static volatile bool     s_ok        = false;
static volatile uint16_t s_errors    = 0;
static uint32_t  s_lastSvcMs = 0;
static uint32_t  s_nextRetry = 0;

/* Reintento del PCA9685 si no respondio en el arranque. Sondear el bus es
 * cuestion de microsegundos, asi que cada 5 s no molesta a nadie. */
static const uint32_t PCA_RETRY_MS = 5000;

/* ==========================================================================
 * Utilidades
 * ========================================================================*/
static inline bool validWheel(uint8_t w) { return w < SUSP_SERVO_COUNT; }

/** ¿Responde algo en la direccion del PCA9685? */
static bool pcaPresent() {
  Wire.beginTransmission((uint8_t)PCA9685_ADDR);
  return Wire.endTransmission() == 0;
}

static bool pcaConfigure() {
  if (!s_pca.begin()) return false;
  /* El oscilador interno del PCA9685 es de 25 MHz segun su hoja de datos,
   * pero en las placas reales se desvia. Si mides la salida y no da 50 Hz,
   * corrige PCA9685_OSC_HZ:
   *      osc_real = PCA9685_OSC_HZ * (50 / frecuencia_medida)
   * (la libreria de Adafruit usa 27 MHz en sus ejemplos de servo porque es
   * lo que midieron en las suyas).                                        */
  s_pca.setOscillatorFrequency(PCA9685_OSC_HZ);
  s_pca.setPWMFreq((float)SUSP_PWM_FREQ_HZ);
  return true;
}

/** Escribe un canal. Devuelve false si el I2C fallo. */
static bool writeChannel(uint8_t wheel, uint16_t us) {
  const uint16_t ticks = suspTicksFromUs(us, SUSP_PWM_FREQ_HZ);
  /* setPWM(canal, inicio, fin): el pulso empieza en la cuenta 0. */
  return s_pca.setPWM(wheel, 0, ticks) == 0;
}

/* ==========================================================================
 * Arranque
 * ========================================================================*/
bool suspensionInit() {
  const ServoCal defaults[SUSP_SERVO_COUNT] = {
    SUSP_CAL_FL, SUSP_CAL_FR, SUSP_CAL_RL, SUSP_CAL_RR
  };

  for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) {
    s_cal[i]     = suspSanitizeCal(defaults[i], SUSP_US_HARD_MIN, SUSP_US_HARD_MAX);
    s_target[i]  = SUSP_DEFAULT_PCT;
    s_current[i] = SUSP_DEFAULT_PCT;
    s_lastUs[i]  = 0;                 /* 0 = "aun no escrito" */
  }

  if (!Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ_HZ)) {
    LOGE("No se pudo abrir el I2C en SDA=%d SCL=%d", I2C_SDA_PIN, I2C_SCL_PIN);
    s_ok = false;
    return false;
  }

  if (!pcaPresent()) {
    LOGE("PCA9685 sin respuesta en 0x%02X (SDA=%d SCL=%d)",
         PCA9685_ADDR, I2C_SDA_PIN, I2C_SCL_PIN);
    s_ok = false;
    return false;
  }

  if (!pcaConfigure()) {
    LOGE("PCA9685 encontrado pero begin() fallo");
    s_ok = false;
    return false;
  }

  s_ok = true;

  /* Posicion de reposo. Es el unico movimiento "de golpe" del sistema y es
   * inevitable: un servo no dice donde esta, asi que en el arranque hay que
   * llevarlo a una posicion conocida. */
  for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) {
    const uint16_t us = suspUsFromPct(s_cal[i], s_current[i]);
    if (writeChannel(i, us)) s_lastUs[i] = us;
    else                     s_errors++;
  }

  LOGI("Suspension lista (PCA9685 0x%02X, %d Hz)", PCA9685_ADDR, SUSP_PWM_FREQ_HZ);
  return true;
}

bool suspensionOk() { return s_ok; }

uint16_t suspensionErrors() { return s_errors; }

/* ==========================================================================
 * Consignas
 * ========================================================================*/
void suspensionSetWheel(uint8_t wheel, float pct) {
  if (!validWheel(wheel)) return;
  s_target[wheel] = suspClampPct(pct);
}

void suspensionSetFront(float pct) {
  pct = suspClampPct(pct);
  s_target[SUSP_FRONT_LEFT]  = pct;
  s_target[SUSP_FRONT_RIGHT] = pct;
}

void suspensionSetRear(float pct) {
  pct = suspClampPct(pct);
  s_target[SUSP_REAR_LEFT]  = pct;
  s_target[SUSP_REAR_RIGHT] = pct;
}

void suspensionSetHeight(float pct) {
  pct = suspClampPct(pct);
  for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) s_target[i] = pct;
}

void suspensionReset() {
  for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) s_target[i] = SUSP_DEFAULT_PCT;
}

float suspensionTargetPct(uint8_t wheel) {
  return validWheel(wheel) ? s_target[wheel] : 0.0f;
}

float suspensionCurrentPct(uint8_t wheel) {
  return validWheel(wheel) ? s_current[wheel] : 0.0f;
}

uint16_t suspensionPulseUs(uint8_t wheel) {
  return validWheel(wheel) ? s_lastUs[wheel] : 0;
}

/* ==========================================================================
 * Servicio
 * ========================================================================*/
void suspensionService(uint32_t nowMs) {
  if (!s_ok) {
    /* Reintento periodico: si el PCA9685 se conecta despues (o hubo un
     * falso contacto), la suspension vuelve sola sin reiniciar la placa. */
    if ((int32_t)(nowMs - s_nextRetry) < 0) return;
    s_nextRetry = nowMs + PCA_RETRY_MS;
    if (pcaPresent() && pcaConfigure()) {
      s_ok = true;
      for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) s_lastUs[i] = 0;
      LOGI("PCA9685 recuperado");
    }
    return;
  }

  const uint32_t dt = nowMs - s_lastSvcMs;
  if (dt < SUSP_SERVICE_MS) return;
  s_lastSvcMs = nowMs;

  for (uint8_t i = 0; i < SUSP_SERVO_COUNT; i++) {
    s_current[i] = suspSlew(s_current[i], s_target[i], SUSP_SLEW_PCT_PER_S, dt);

    const uint16_t us = suspUsFromPct(s_cal[i], s_current[i]);

    /* Banda muerta: no se reescribe por decimas de microsegundo, que es lo
     * que hace vibrar a un SG90 parado. */
    const int32_t diff = (int32_t)us - (int32_t)s_lastUs[i];
    if (s_lastUs[i] != 0 && diff < SUSP_DEADBAND_US && diff > -SUSP_DEADBAND_US) continue;

    if (writeChannel(i, us)) {
      s_lastUs[i] = us;
    } else if (++s_errors > 20) {
      /* El bus se ha caido: se marca como no disponible y el reintento
       * periodico se encargara. Conducir no depende de esto. */
      LOGW("PCA9685: demasiados errores de I2C, se marca como no disponible");
      s_ok        = false;
      s_errors    = 0;
      s_nextRetry = nowMs + PCA_RETRY_MS;
      return;
    }
  }
}
