#include "motors.h"
#include "hal_pwm.h"

static DriveLogic s_logic;
static bool       s_ready   = false;

/* El DriveLogic lo tocan dos nucleos: la tarea del servidor web mete
 * ordenes y loop() avanza las rampas. Las secciones criticas son de unos
 * pocos microsegundos (unas asignaciones o la aritmetica de la rampa), asi
 * que un spinlock es mas barato y mas predecible que un mutex. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* Ultimo valor escrito en cada canal. Sirve para no repetir escrituras
 * identicas en cada vuelta de loop(). Se inicializa a un valor imposible
 * para forzar la primera escritura. */
static int16_t    s_lastLeft  = 0x7FFF;
static int16_t    s_lastRight = 0x7FFF;

#if L298N_ALLOW_ACTIVE_BRAKE
static uint32_t   s_brakeUntil = 0;
static bool       s_lastBrake  = false;
#endif

/* ==========================================================================
 * Arranque
 * ========================================================================*/
void motorsPreInit() {
  /* Primero el nivel, luego el modo: asi el pin no llega a dar un pulso
   * alto al pasar a salida. */
  digitalWrite((uint8_t)MOT_LEFT_ENA,  LOW);
  digitalWrite((uint8_t)MOT_LEFT_IN1,  LOW);
  digitalWrite((uint8_t)MOT_LEFT_IN2,  LOW);
  digitalWrite((uint8_t)MOT_RIGHT_IN3, LOW);
  digitalWrite((uint8_t)MOT_RIGHT_IN4, LOW);
  digitalWrite((uint8_t)MOT_RIGHT_ENB, LOW);

  pinMode((uint8_t)MOT_LEFT_ENA,  OUTPUT);
  pinMode((uint8_t)MOT_LEFT_IN1,  OUTPUT);
  pinMode((uint8_t)MOT_LEFT_IN2,  OUTPUT);
  pinMode((uint8_t)MOT_RIGHT_IN3, OUTPUT);
  pinMode((uint8_t)MOT_RIGHT_IN4, OUTPUT);
  pinMode((uint8_t)MOT_RIGHT_ENB, OUTPUT);

  digitalWrite((uint8_t)MOT_LEFT_ENA,  LOW);
  digitalWrite((uint8_t)MOT_LEFT_IN1,  LOW);
  digitalWrite((uint8_t)MOT_LEFT_IN2,  LOW);
  digitalWrite((uint8_t)MOT_RIGHT_IN3, LOW);
  digitalWrite((uint8_t)MOT_RIGHT_IN4, LOW);
  digitalWrite((uint8_t)MOT_RIGHT_ENB, LOW);
}

bool motorsInit() {
  const DriveTuning tuning = {
    MOTOR_PWM_MAX,                      /* maxDuty      */
    DRIVE_MIN_DUTY,                     /* minDuty      */
    DRIVE_ACCEL_DUTY_PER_S,             /* accelPerS    */
    DRIVE_FRICTION_DUTY_PER_S,          /* frictionPerS */
    DRIVE_REVERSE_DUTY_PER_S,           /* reversePerS  */
    DRIVE_TURN_SCALE_PCT,               /* turnScalePct */
    DRIVE_CMD_TIMEOUT_MS                /* cmdTimeoutMs */
  };
  s_logic.begin(tuning, millis());

  const bool okA = pwmAttach((uint8_t)MOT_LEFT_ENA,  LEDC_CH_MOT_ENA,
                             MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);
  const bool okB = pwmAttach((uint8_t)MOT_RIGHT_ENB, LEDC_CH_MOT_ENB,
                             MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS);

  s_ready = okA && okB;
  if (!s_ready) {
    /* Sin PWM no se conduce. Los pines se quedan en estado seguro. */
    LOGE("LEDC no acepto %d Hz con %d bits (ENA=%d ENB=%d)",
         MOTOR_PWM_FREQ_HZ, MOTOR_PWM_BITS, (int)okA, (int)okB);
    motorsPreInit();
    return false;
  }

  pwmWrite((uint8_t)MOT_LEFT_ENA,  LEDC_CH_MOT_ENA,  0);
  pwmWrite((uint8_t)MOT_RIGHT_ENB, LEDC_CH_MOT_ENB,  0);

  /* Velocidad inicial del slider. Hasta aqui el tope estaba a cero. */
  s_logic.setSpeedLimit(DRIVE_DEFAULT_MAX_DUTY);
  return true;
}

bool motorsReady() { return s_ready; }

/* ==========================================================================
 * API de control (desde la tarea del servidor web)
 * ========================================================================*/
void motorsCommand(DriveCmd cmd, uint32_t nowMs) {
  portENTER_CRITICAL(&s_mux);
  s_logic.command(cmd, nowMs);
  portEXIT_CRITICAL(&s_mux);
}

void motorsHeartbeat(uint32_t nowMs) {
  portENTER_CRITICAL(&s_mux);
  s_logic.heartbeat(nowMs);
  portEXIT_CRITICAL(&s_mux);
}

void motorsSetSpeedLimit(uint16_t duty) {
  portENTER_CRITICAL(&s_mux);
  s_logic.setSpeedLimit(duty);
  portEXIT_CRITICAL(&s_mux);
}

void motorsSetBrakeMode(BrakeMode mode) {
  portENTER_CRITICAL(&s_mux);
  s_logic.setBrakeMode(mode);
  portEXIT_CRITICAL(&s_mux);
}

void motorsSetFrictionRate(uint16_t dutyPerS) {
  portENTER_CRITICAL(&s_mux);
  s_logic.setFrictionRate(dutyPerS);
  portEXIT_CRITICAL(&s_mux);
}

void motorsEmergencyStop(uint32_t nowMs) {
  portENTER_CRITICAL(&s_mux);
  s_logic.emergencyStop(nowMs);
  portEXIT_CRITICAL(&s_mux);
  /* El corte se escribe aqui mismo, sin esperar a la siguiente vuelta de
   * loop(): una parada de emergencia no espera a nadie. */
  if (s_ready) {
    pwmWrite((uint8_t)MOT_LEFT_ENA,  LEDC_CH_MOT_ENA, 0);
    pwmWrite((uint8_t)MOT_RIGHT_ENB, LEDC_CH_MOT_ENB, 0);
    digitalWrite((uint8_t)MOT_LEFT_IN1,  LOW);
    digitalWrite((uint8_t)MOT_LEFT_IN2,  LOW);
    digitalWrite((uint8_t)MOT_RIGHT_IN3, LOW);
    digitalWrite((uint8_t)MOT_RIGHT_IN4, LOW);
    /* Forzar que loop() reescriba: sin esto, una carrera entre nucleos
     * podria dejar el ultimo valor antiguo puesto. */
    s_lastLeft  = 0x7FFF;
    s_lastRight = 0x7FFF;
  }
}

void motorsResume(uint32_t nowMs) {
  portENTER_CRITICAL(&s_mux);
  s_logic.resume(nowMs);
  portEXIT_CRITICAL(&s_mux);
}

DriveSnapshot motorsSnapshot(uint32_t nowMs) {
  DriveSnapshot s;
  portENTER_CRITICAL(&s_mux);
  s.left         = s_logic.left();
  s.right        = s_logic.right();
  s.speedLimit   = s_logic.speedLimit();
  s.frictionRate = s_logic.frictionRate();
  s.commandAgeMs = s_logic.commandAge(nowMs);
  s.cmd          = s_logic.activeCmd();
  s.stop         = s_logic.stopCause();
  s.mode         = s_logic.brakeMode();
  s.emergency    = s_logic.emergency();
  portEXIT_CRITICAL(&s_mux);
  return s;
}

/* ==========================================================================
 * Escritura en el puente H
 * ========================================================================*/
static void applyChannel(uint8_t in1, uint8_t in2, uint8_t enPin, uint8_t enCh,
                         int16_t duty, bool invert, bool brakeNow) {
  if (invert) duty = (int16_t)-duty;

  if (duty == 0) {
#if L298N_ALLOW_ACTIVE_BRAKE
    if (brakeNow) {
      /* Parada rapida segun la tabla del L298: EN en alto con IN1 = IN2.
       * Desactivado por defecto; ver car_config.h seccion 4. */
      digitalWrite(in1, LOW);
      digitalWrite(in2, LOW);
      pwmWrite(enPin, enCh, MOTOR_PWM_MAX);
      return;
    }
#else
    (void)brakeNow;
#endif
    /* Reposo: salidas desactivadas. El motor queda en rueda libre, que es
     * justo el comportamiento del modo inercia y el estado seguro. */
    pwmWrite(enPin, enCh, 0);
    digitalWrite(in1, LOW);
    digitalWrite(in2, LOW);
    return;
  }

  const bool forward = (duty > 0);
  const uint32_t mag = (uint32_t)(forward ? duty : -duty);

  /* Primero el sentido, despues el PWM. drive_logic garantiza que todo
   * cambio de sentido pasa por duty = 0, asi que estas dos lineas nunca se
   * ejecutan con el motor tirando. */
  digitalWrite(in1, forward ? HIGH : LOW);
  digitalWrite(in2, forward ? LOW  : HIGH);
  pwmWrite(enPin, enCh, mag);
}

void motorsService(uint32_t nowMs) {
  portENTER_CRITICAL(&s_mux);
  s_logic.update(nowMs);
  const int16_t   l    = s_logic.left();
  const int16_t   r    = s_logic.right();
  const BrakeMode mode = s_logic.brakeMode();
  const bool      emg  = s_logic.emergency();
  portEXIT_CRITICAL(&s_mux);

  if (!s_ready) return;

  bool brakeNow = false;
#if L298N_ALLOW_ACTIVE_BRAKE
  /* El freno activo solo tiene sentido en modo friccion y solo un rato:
   * dejar el puente cortocircuitando el motor para siempre lo calienta
   * sin ninguna ventaja. */
  if (l == 0 && r == 0) {
    if (s_lastLeft != 0 || s_lastRight != 0) s_brakeUntil = nowMs + DRIVE_BRAKE_HOLD_MS;
    brakeNow = (mode == BRAKE_FRICTION) && !emg &&
               ((int32_t)(s_brakeUntil - nowMs) > 0);
  }
  /* Tambien hay que reescribir cuando el freno se SUELTA, o el puente se
   * quedaria cortocircuitando el motor para siempre. */
  const bool brakeChanged = (brakeNow != s_lastBrake);
  s_lastBrake = brakeNow;
#else
  const bool brakeChanged = false;
  (void)mode;
  (void)emg;
#endif

  /* Nada que cambiar: ni el duty ni el estado del freno. No se reescriben
   * los pines por gusto en cada vuelta. */
  if (l == s_lastLeft && r == s_lastRight && !brakeChanged) return;

  applyChannel((uint8_t)MOT_LEFT_IN1,  (uint8_t)MOT_LEFT_IN2,
               (uint8_t)MOT_LEFT_ENA,  LEDC_CH_MOT_ENA,
               l, MOT_LEFT_INVERT != 0, brakeNow);

  applyChannel((uint8_t)MOT_RIGHT_IN3, (uint8_t)MOT_RIGHT_IN4,
               (uint8_t)MOT_RIGHT_ENB, LEDC_CH_MOT_ENB,
               r, MOT_RIGHT_INVERT != 0, brakeNow);

  s_lastLeft  = l;
  s_lastRight = r;
}
