#include "motors.h"
#include "hal_pwm.h"

/* Consignas objetivo (-100..100) y valores realmente aplicados. */
static float    s_targetL = 0, s_targetR = 0;
static float    s_curL    = 0, s_curR    = 0;
static uint32_t s_lastMs  = 0;
static bool     s_ready   = false;

/* La parada de emergencia llega desde la tarea del servidor web, mientras
 * motorsService() puede estar a medio escribir el PWM en el core 1. Sin
 * esto, el ultimo valor escrito podria ser el de antes de la parada y,
 * como despues consigna y valor actual ya coinciden, nadie volveria a
 * escribir el cero: el motor se quedaria girando. Esta bandera obliga a
 * repetir la escritura en la siguiente vuelta. */
static volatile bool s_forcePush = false;

/* ---------------------------------------------------------------------- */

void motorsPreInit() {
  /* Lo PRIMERO de todo en setup(): forzar las 4 entradas a LOW para que el
   * robot no pueda arrancar con los motores girando. */
  const uint8_t pins[] = {
    MOT_LEFT_IN1, MOT_LEFT_IN2, MOT_RIGHT_IN3, MOT_RIGHT_IN4
#if L298N_USE_ENABLE_PINS
    , MOT_LEFT_ENA, MOT_RIGHT_ENB
#endif
  };
  for (uint8_t i = 0; i < sizeof(pins); i++) {
    pinMode(pins[i], OUTPUT);
    digitalWrite(pins[i], LOW);
  }
}

void motorsInit() {
  bool ok = true;

#if L298N_USE_ENABLE_PINS
  /* Con ENA/ENB el PWM va en los enables y las IN son digitales puras:
   * asi solo se gastan 2 canales LEDC en vez de 4. */
  pinMode(MOT_LEFT_IN1,  OUTPUT);
  pinMode(MOT_LEFT_IN2,  OUTPUT);
  pinMode(MOT_RIGHT_IN3, OUTPUT);
  pinMode(MOT_RIGHT_IN4, OUTPUT);
  ok &= pwmAttach(MOT_LEFT_ENA,  LEDC_CH_MOT_ENA, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  ok &= pwmAttach(MOT_RIGHT_ENB, LEDC_CH_MOT_ENB, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  pwmWrite(MOT_LEFT_ENA,  LEDC_CH_MOT_ENA, 0);
  pwmWrite(MOT_RIGHT_ENB, LEDC_CH_MOT_ENB, 0);
#else
  ok &= pwmAttach(MOT_LEFT_IN1,  LEDC_CH_MOT_L1, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  ok &= pwmAttach(MOT_LEFT_IN2,  LEDC_CH_MOT_L2, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  ok &= pwmAttach(MOT_RIGHT_IN3, LEDC_CH_MOT_R3, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  ok &= pwmAttach(MOT_RIGHT_IN4, LEDC_CH_MOT_R4, MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  pwmWrite(MOT_LEFT_IN1,  LEDC_CH_MOT_L1, 0);
  pwmWrite(MOT_LEFT_IN2,  LEDC_CH_MOT_L2, 0);
  pwmWrite(MOT_RIGHT_IN3, LEDC_CH_MOT_R3, 0);
  pwmWrite(MOT_RIGHT_IN4, LEDC_CH_MOT_R4, 0);
#endif

  s_lastMs = millis();
  s_ready  = true;
  if (!ok) LOGE("LEDC: fallo al configurar algun canal de motores");
  LOGI("Motores listos (IN1=%d IN2=%d IN3=%d IN4=%d)",
       MOT_LEFT_IN1, MOT_LEFT_IN2, MOT_RIGHT_IN3, MOT_RIGHT_IN4);
}

/* Traduce -100..100 a las dos salidas PWM de un canal del L298N. */
static void applyChannel(int8_t invert, float value,
                         uint8_t pinA, uint8_t chA,
                         uint8_t pinB, uint8_t chB) {
  if (invert) value = -value;

  /* Zona muerta: por debajo del minimo el motor solo zumba. */
  float mag = fabsf(value);
  uint32_t duty = 0;
  if (mag > 0.5f) {
    if (mag < MOTOR_MIN_DUTY_PCT) mag = MOTOR_MIN_DUTY_PCT;
    duty = (uint32_t)((mag / 100.0f) * MOTOR_PWM_MAX + 0.5f);
    if (duty > (uint32_t)MOTOR_PWM_MAX) duty = MOTOR_PWM_MAX;
  }

  if (duty == 0) {
    /* Rueda libre: ambas entradas a 0. */
    pwmWrite(pinA, chA, 0);
    pwmWrite(pinB, chB, 0);
  } else if (value > 0) {
    pwmWrite(pinB, chB, 0);
    pwmWrite(pinA, chA, duty);
  } else {
    pwmWrite(pinA, chA, 0);
    pwmWrite(pinB, chB, duty);
  }
}

static void pushToHardware() {
  if (!s_ready) return;

#if L298N_USE_ENABLE_PINS
  /* Con ENA/ENB el PWM va en el enable y las IN solo marcan sentido. */
  float ml = fabsf(s_curL), mr = fabsf(s_curR);
  if (ml > 0.5f && ml < MOTOR_MIN_DUTY_PCT) ml = MOTOR_MIN_DUTY_PCT;
  if (mr > 0.5f && mr < MOTOR_MIN_DUTY_PCT) mr = MOTOR_MIN_DUTY_PCT;

  float vl = MOT_LEFT_INVERT  ? -s_curL : s_curL;
  float vr = MOT_RIGHT_INVERT ? -s_curR : s_curR;

  digitalWrite(MOT_LEFT_IN1,  vl > 0.5f);
  digitalWrite(MOT_LEFT_IN2,  vl < -0.5f);
  digitalWrite(MOT_RIGHT_IN3, vr > 0.5f);
  digitalWrite(MOT_RIGHT_IN4, vr < -0.5f);

  pwmWrite(MOT_LEFT_ENA,  LEDC_CH_MOT_ENA,
           (uint32_t)((ml / 100.0f) * MOTOR_PWM_MAX));
  pwmWrite(MOT_RIGHT_ENB, LEDC_CH_MOT_ENB,
           (uint32_t)((mr / 100.0f) * MOTOR_PWM_MAX));
#else
  applyChannel(MOT_LEFT_INVERT,  s_curL,
               MOT_LEFT_IN1,  LEDC_CH_MOT_L1, MOT_LEFT_IN2,  LEDC_CH_MOT_L2);
  applyChannel(MOT_RIGHT_INVERT, s_curR,
               MOT_RIGHT_IN3, LEDC_CH_MOT_R3, MOT_RIGHT_IN4, LEDC_CH_MOT_R4);
#endif
}

void motorsService() {
  uint32_t now = millis();
  uint32_t dt  = now - s_lastMs;
  if (dt == 0) return;
  s_lastMs = now;
  if (dt > 100) dt = 100;              /* protege ante un loop lento */

  float step = (MOTOR_RAMP_PCT_PER_S * dt) / 1000.0f;
  bool  changed = false;

  /* Frenar es instantaneo; acelerar sigue la rampa. */
  float dl = s_targetL - s_curL;
  if (fabsf(dl) > 0.01f) {
    bool braking = (fabsf(s_targetL) < fabsf(s_curL)) ||
                   (s_targetL * s_curL < 0);
    if (braking || fabsf(dl) <= step) s_curL = s_targetL;
    else                              s_curL += (dl > 0 ? step : -step);
    changed = true;
  }
  float dr = s_targetR - s_curR;
  if (fabsf(dr) > 0.01f) {
    bool braking = (fabsf(s_targetR) < fabsf(s_curR)) ||
                   (s_targetR * s_curR < 0);
    if (braking || fabsf(dr) <= step) s_curR = s_targetR;
    else                              s_curR += (dr > 0 ? step : -step);
    changed = true;
  }

  if (changed || s_forcePush) {
    s_forcePush = false;
    pushToHardware();
  }
}

void motorsDrive(int left, int right) {
  s_targetL = constrain(left,  -100, 100);
  s_targetR = constrain(right, -100, 100);
}

void motorsStop() {
  s_targetL = s_targetR = 0;
}

void motorsEmergencyStop() {
  s_targetL = s_targetR = 0;
  s_curL    = s_curR    = 0;
  pushToHardware();                    /* sin rampa: corta ya          */
  s_forcePush = true;                  /* y se repite en la siguiente
                                          vuelta, por si esta llamada
                                          venia de otro nucleo         */
}

void motorsForward(uint8_t speedPct)  { motorsDrive( speedPct,  speedPct); }
void motorsBackward(uint8_t speedPct) { motorsDrive(-speedPct, -speedPct); }
/* Giro sobre el propio eje: un lado adelante y el otro atras. */
void motorsTurnLeft(uint8_t speedPct)  { motorsDrive(-speedPct,  speedPct); }
void motorsTurnRight(uint8_t speedPct) { motorsDrive( speedPct, -speedPct); }

bool motorsMoving() {
  return fabsf(s_curL) > 0.5f || fabsf(s_curR) > 0.5f ||
         fabsf(s_targetL) > 0.5f || fabsf(s_targetR) > 0.5f;
}

int motorsCurrentLeft()  { return (int)s_curL; }
int motorsCurrentRight() { return (int)s_curR; }
