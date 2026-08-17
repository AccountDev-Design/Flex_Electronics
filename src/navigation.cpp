#include "navigation.h"
#include "motors.h"
#include "ultrasonic.h"
#include "servos.h"
#include "messages.h"
#include "oled_face.h"
#include "camera_ai.h"

/* ==========================================================================
 * Estado interno
 * ========================================================================*/
static NavState  s_state    = ST_BOOT;
static uint32_t  s_stateMs  = 0;
static uint8_t   s_sub      = 0;        /* subfase dentro de un estado */

/* Escritos desde las tareas del servidor web -> volatiles y de 32 bits,
 * que en Xtensa se escriben de forma atomica. No hace falta mutex. */
static volatile RobotMode s_mode        = MODE_MANUAL;
static volatile uint32_t  s_speedPct    = MOTOR_DEFAULT_SPEED_PCT;
static volatile uint32_t  s_manualCmd   = DRIVE_STOP;
static volatile uint32_t  s_manualCmdMs = 0;
static volatile uint32_t  s_emergency   = 0;
static volatile uint32_t  s_modeChanged = 0;

/* Resultado del barrido con el cuello */
static float     s_scanLeft   = NAN;
static float     s_scanCenter = NAN;
static float     s_scanRight  = NAN;
static uint32_t  s_scanCycle0 = 0;

/* Giro en curso */
static int8_t    s_turnDir    = 0;
static uint32_t  s_turnMs     = 0;

static uint8_t   s_appliedSpeed = 0;
static uint32_t  s_neckSweepMs  = 0;
static uint32_t  s_lastIdleChat = 0;
static uint32_t  s_lastSensorWarnMs = 0;   /* aparte del idle chat, para que
                                              un aviso no reinicie al otro */

/* --------------------------------------------------------- memoria -------
 * Esto es el sistema anti-atasco: el robot recuerda cuantas veces lo ha
 * intentado, hacia donde giro y si el obstaculo se parece sospechosamente
 * al anterior. Sin esta memoria acabaria haciendo izquierda-derecha
 * eternamente, que es justo lo que no se quiere.
 * ------------------------------------------------------------------------*/
struct EscapeMemory {
  uint8_t  attempts;        /* intentos en este atasco            */
  int8_t   lastTurnDir;     /* -1 izquierda, +1 derecha           */
  uint8_t  sameDirCount;    /* veces seguidas girando igual       */
  float    lastObstacleCm;  /* a que distancia paro la vez pasada */
  uint32_t lastObstacleMs;
  uint8_t  similarCount;    /* cuantas veces la MISMA situacion   */
  uint32_t trappedSinceMs;  /* desde cuando lleva atascado        */
  uint8_t  desperation;     /* cuantos RECOVER lleva encadenados  */
};
static EscapeMemory s_mem;

static void memReset() {
  s_mem.attempts       = 0;
  s_mem.sameDirCount   = 0;
  s_mem.similarCount   = 0;
  s_mem.trappedSinceMs = 0;
}

/* ==========================================================================
 * Utilidades
 * ========================================================================*/
static void enter(NavState s) {
  s_state   = s;
  s_stateMs = millis();
  s_sub     = 0;
}

static void subPhase(uint8_t p) {
  s_sub     = p;
  s_stateMs = millis();
}

static bool elapsed(uint32_t ms) { return (millis() - s_stateMs) >= ms; }

/**
 * Capa de seguridad. Esta POR ENCIMA de la IA y de la maquina de estados:
 * da igual lo bonito que sea el plan, si hay una pared a 12 cm no se avanza.
 */
static void safeDrive(int left, int right) {
  int sum = left + right;

  if (sum > 0) {                                   /* intenta avanzar */
    float df = ultraFront();
    if (!isnan(df) && df < NAV_CRITICAL_CM) { motorsStop(); return; }
  } else if (sum < 0) {                            /* intenta retroceder */
    float dr = ultraRear();
    if (!isnan(dr) && dr < NAV_REAR_CRITICAL_CM) { motorsStop(); return; }
  }
  /* sum == 0 es rotacion sobre el eje: nunca se bloquea, porque girar es
   * precisamente como se sale de un rincon. */
  motorsDrive(left, right);
}

/**
 * Velocidad para modo autonomo.
 * Nunca acelera con un obstaculo cerca, y la camara puede pedir que baje
 * (pero jamas que suba).
 */
static uint8_t autoSpeed() {
  float base = min((uint32_t)s_speedPct, (uint32_t)AUTO_MAX_SPEED_PCT);

  float df = ultraFront();
  if (isnan(df)) {
    /* Sin medida fiable del frente (filtro recien reiniciado tras mover el
     * cuello, o eco perdido) se avanza despacio. Nunca a toda velocidad a
     * ciegas. */
    if (base > 40.0f) base = 40.0f;
  } else if (df < NAV_OBSTACLE_SLOW_CM) {
    float k = (df - NAV_OBSTACLE_STOP_CM) /
              (NAV_OBSTACLE_SLOW_CM - NAV_OBSTACLE_STOP_CM);
    k = constrain(k, 0.0f, 1.0f);
    base *= (0.35f + 0.65f * k);         /* frena de forma progresiva */
  }

  /* --- fusion con la camara: solo puede recortar --- */
  char  label[20];
  float conf;
  uint32_t detMs;
  aiCurrent(label, sizeof(label), conf, detMs);
  if (strcmp(label, "none") != 0) {
    bool  isPerson = (strcmp(label, "person") == 0);
    float nearCm   = isPerson ? FUSION_PERSON_NEAR_CM : FUSION_OBJECT_NEAR_CM;
    if (!isnan(df) && df < nearCm) base *= FUSION_SLOW_FACTOR;
  }

  if (base < MOTOR_MIN_DUTY_PCT) base = MOTOR_MIN_DUTY_PCT;
  if (base > 100) base = 100;
  return (uint8_t)base;
}

/** Angulo de giro segun el intento, con algo de azar controlado. */
static int escapeAngleFor(uint8_t attempt) {
  static const int base[] = { 35, 70, 95, 150, 175 };
  int a = base[min<uint8_t>(attempt, 4)];
  a += (int)random(-12, 13);              /* rompe los patrones repetidos */
  return constrain(a, 20, 200);
}

/**
 * Elige hacia donde girar.
 * Primero mira los sensores; el azar solo entra cuando de verdad da igual
 * o cuando lo de antes no funciono.
 */
static int8_t chooseDirection() {
  float l = s_scanLeft, r = s_scanRight;
  int8_t dir;

  if (isnan(l) && isnan(r)) {
    dir = (random(2) == 0) ? -1 : 1;                  /* sin datos */
  } else if (isnan(l)) {
    dir = 1;
  } else if (isnan(r)) {
    dir = -1;
  } else if (fabsf(l - r) < NAV_SCAN_SIMILAR_CM) {
    /* Los dos lados se parecen: aqui si tiene sentido el azar, pero
     * sesgado en contra del giro anterior para no repetir el bucle. */
    if (s_mem.lastTurnDir != 0 && random(100) < 75) dir = (int8_t)-s_mem.lastTurnDir;
    else                                            dir = (random(2) == 0) ? -1 : 1;
  } else {
    dir = (l > r) ? -1 : 1;                           /* al lado mas libre */
  }

  /* Anti-bucle: dos veces seguidas al mismo lado sin exito -> cambia. */
  if (dir == s_mem.lastTurnDir && s_mem.sameDirCount >= 2) dir = (int8_t)-dir;

  if (dir == s_mem.lastTurnDir) s_mem.sameDirCount++;
  else                          s_mem.sameDirCount = 1;
  s_mem.lastTurnDir = dir;
  return dir;
}

/** Mueve el cuello si el usuario no lo tiene cogido. */
static void neckLook(int pan, int tilt) { servosAutoTarget(pan, tilt); }

/* ==========================================================================
 * API publica
 * ========================================================================*/
void navInit() {
  memset(&s_mem, 0, sizeof(s_mem));
  s_mode        = MODE_MANUAL;
  s_speedPct    = MOTOR_DEFAULT_SPEED_PCT;
  s_manualCmd   = DRIVE_STOP;
  s_manualCmdMs = 0;             /* asi el failsafe ya empieza en STOP */
  s_emergency   = 0;
  enter(ST_IDLE);
}

void navSetMode(RobotMode m) {
  if (s_mode != m) {
    s_mode        = m;
    s_modeChanged = 1;
    s_manualCmd   = DRIVE_STOP;  /* al cambiar de modo, nunca heredar marcha */
    s_manualCmdMs = 0;
  }
}
RobotMode navGetMode() { return (RobotMode)s_mode; }

void navManualCommand(DriveCmd cmd) {
  if (cmd == DRIVE_STOP) {
    /* STOP tiene prioridad maxima y efecto inmediato. */
    s_manualCmd = DRIVE_STOP;
    motorsEmergencyStop();
  } else {
    s_manualCmd = cmd;
  }
  s_manualCmdMs = millis();
}

void navSetSpeed(uint8_t pct) { s_speedPct = (pct > 100) ? 100 : pct; }
uint8_t navGetSpeed()         { return (uint8_t)s_speedPct; }

void navEmergencyStop() {
  s_emergency   = 1;
  s_manualCmd   = DRIVE_STOP;
  s_manualCmdMs = 0;
  motorsEmergencyStop();
}

void navResume() {
  s_emergency = 0;
  enter(ST_IDLE);
}

NavState navGetState()      { return s_state; }
uint8_t  navEscapeAttempts(){ return s_mem.attempts; }
int8_t   navLastTurnDir()   { return s_mem.lastTurnDir; }
uint8_t  navAppliedSpeed()  { return s_appliedSpeed; }

void navScanDistances(float &left, float &center, float &right) {
  left = s_scanLeft; center = s_scanCenter; right = s_scanRight;
}

/* ==========================================================================
 * Estados
 * ========================================================================*/

static void doManual() {
  uint32_t now = millis();

  /* --- FAILSAFE: si el navegador deja de renovar el comando, se para ---
   * Un paquete perdido no puede dejar al robot avanzando para siempre. */
  DriveCmd cmd = (DriveCmd)s_manualCmd;
  if ((now - s_manualCmdMs) > MANUAL_CMD_TIMEOUT_MS) {
    cmd = DRIVE_STOP;
    s_manualCmd = DRIVE_STOP;      /* un comando viejo no puede revivir */
  }

  uint8_t sp = (uint8_t)s_speedPct;
  s_appliedSpeed = (cmd == DRIVE_STOP) ? 0 : sp;

  switch (cmd) {
    case DRIVE_FORWARD:  safeDrive(sp, sp);   break;
    case DRIVE_BACKWARD: safeDrive(-sp, -sp); break;
    case DRIVE_LEFT:     safeDrive(-sp, sp);  break;
    case DRIVE_RIGHT:    safeDrive(sp, -sp);  break;
    default:             motorsStop();        break;
  }
}

static void doExplore() {
  uint32_t now = millis();
  float df = ultraFront();

  /* --- sin sensor frontal no se circula ------------------------------- */
  /* Si lleva mas de US_STALE_MS sin un solo eco valido, el sensor esta
   * desconectado o roto. Avanzar sin el seria conducir con los ojos
   * cerrados, asi que se para y se avisa. */
  if (!ultraFrontHealthy()) {
    motorsStop();
    s_appliedSpeed = 0;
    if (millis() - s_lastSensorWarnMs > 8000) {
      s_lastSensorWarnMs = millis();
      messagesCritical("No veo el frente. Me paro.");
    }
    return;
  }

  /* --- obstaculo delante: parar YA --- */
  if (!isnan(df) && df < NAV_OBSTACLE_STOP_CM) {
    motorsStop();
    s_scanCenter = df;
    enter(ST_OBSTACLE_DETECTED);
    return;
  }

  uint8_t sp = autoSpeed();
  s_appliedSpeed = sp;
  safeDrive(sp, sp);

  /* --- vaiven suave de la cabeza, solo si hay sitio de sobra ---------
   * Con el HC-SR04 montado en el cuello, mirar muy de lado mientras se
   * avanza equivaldria a dejar de vigilar el frente. */
  if (now - s_neckSweepMs > NECK_IDLE_SWEEP_MS) {
    s_neckSweepMs = now;
    bool roomy = isnan(df) || df > NAV_OBSTACLE_SLOW_CM;
#if FRONT_SENSOR_ON_NECK
    int amp = roomy ? NECK_DRIVE_SWEEP_DEG : 0;
#else
    int amp = roomy ? 35 : 12;
#endif
    if (amp > 0) {
      neckLook(PAN_CENTER_DEG + (int)random(-amp, amp + 1),
               TILT_CENTER_DEG + (int)random(-6, 7));
    } else {
      neckLook(PAN_CENTER_DEG, TILT_CENTER_DEG);
    }
  }
}

static void doObstacleDetected() {
  if (s_sub == 0) {
    motorsStop();
    uint32_t now = millis();
    float df = ultraFront();

    /* --- memoria: registrar el evento --- */
    if (s_mem.trappedSinceMs == 0) s_mem.trappedSinceMs = now;

    if (!isnan(df) && !isnan(s_mem.lastObstacleCm) &&
        (now - s_mem.lastObstacleMs) < NAV_SIMILAR_WINDOW_MS &&
        fabsf(df - s_mem.lastObstacleCm) < NAV_SIMILAR_TOL_CM) {
      s_mem.similarCount++;         /* otra vez la misma pared... */
    } else {
      s_mem.similarCount = 0;
    }
    s_mem.lastObstacleCm = df;
    s_mem.lastObstacleMs = now;

    messagesEmit(CAT_OBSTACLE);
    subPhase(1);
    return;
  }

  /* Pausa corta para que la medida se estabilice con el robot parado. */
  if (elapsed(NAV_SETTLE_MS)) {
    /* Si lleva viendo lo mismo una y otra vez, no insistas: replantea. */
    if (s_mem.similarCount >= 3) { enter(ST_RECOVER); return; }
    enter(ST_CHECK_REAR);
  }
}

static void doCheckRear() {
  float dr = ultraRear();

  /* Detras hay sitio -> retroceder un poco da mucho margen para girar. */
  if (!isnan(dr) && dr > NAV_REAR_CLEAR_CM) {
    enter(ST_ESCAPE_REVERSE);
    return;
  }

  /* Detras tampoco: toca girar sin retroceder. */
  messagesEmit(CAT_REAR_BLOCKED);
  enter(ST_SCAN_LEFT);
}

static void doEscapeReverse() {
  float dr = ultraRear();
  bool  blocked = (!isnan(dr) && dr < NAV_REAR_CLEAR_CM * 0.6f);

  if (!elapsed(NAV_REVERSE_MS) && !blocked) {
    s_appliedSpeed = MOTOR_REVERSE_SPEED_PCT;
    safeDrive(-MOTOR_REVERSE_SPEED_PCT, -MOTOR_REVERSE_SPEED_PCT);
    return;
  }

  motorsStop();
  s_appliedSpeed = 0;
  enter(ST_SCAN_LEFT);
}

/** Barrido con el cuello. Comun a SCAN_LEFT y SCAN_RIGHT. */
static void doScan(int panTarget, float &result, NavState nextState) {
  switch (s_sub) {
    case 0:
      motorsStop();
      s_appliedSpeed = 0;
      if (s_state == ST_SCAN_LEFT) messagesEmit(CAT_SEARCHING);

      /* Si el usuario tiene cogido el joystick, el cuello es suyo: la IA
       * no se lo quita. En ese caso se renuncia a esta medida (queda NAN)
       * en vez de leer apuntando a otro lado y decidir con datos falsos. */
      if (!servosAutoTarget(panTarget, TILT_CENTER_DEG)) {
        result = NAN;
        enter(nextState);
        break;
      }
      /* Los ojos acompanan la exploracion. */
      faceSetMood(FACE_THINKING, 0);
      subPhase(1);
      break;

    case 1:
      /* Esperar a que el servo llegue de verdad. */
      if (servosAtTarget(3.0f) || elapsed(1500)) {
        ultraResetFrontFilter();     /* las medidas de antes eran de otra
                                        direccion: no se pueden mezclar */
        s_scanCycle0 = ultraCycles();
        subPhase(2);
      }
      break;

    case 2:
      /* Esperar unas cuantas medidas frescas en esta posicion. */
      if ((ultraCycles() - s_scanCycle0) >= NAV_SCAN_SAMPLES ||
          elapsed(NAV_SCAN_SETTLE_MS + 600)) {
        result = ultraFront();
        enter(nextState);
      }
      break;
  }
}

static void doDecideTurn() {
  /* Volver a mirar al frente antes de girar. */
  if (s_sub == 0) {
    neckLook(PAN_CENTER_DEG, TILT_CENTER_DEG);
    ultraResetFrontFilter();

    int8_t dir = chooseDirection();
    s_turnDir  = dir;

    int angle = escapeAngleFor(s_mem.attempts);
    s_turnMs  = (uint32_t)(angle * TURN_MS_PER_DEG);

    /* Compara y lo dice en voz alta, como pedia el usuario. */
    int8_t reported = 0;
    if (!isnan(s_scanLeft) && !isnan(s_scanRight)) {
      if (fabsf(s_scanLeft - s_scanRight) >= NAV_SCAN_SIMILAR_CM)
        reported = (s_scanLeft > s_scanRight) ? -1 : 1;
    } else {
      reported = dir;
    }
    messagesScanDecision(reported, s_scanLeft, s_scanRight);

    LOGI("Escape: izq=%.0f centro=%.0f der=%.0f -> %s %d grados (intento %u)",
         s_scanLeft, s_scanCenter, s_scanRight,
         dir < 0 ? "IZQUIERDA" : "DERECHA", angle, s_mem.attempts);

    subPhase(1);
    return;
  }

  if (s_sub == 1) {
    s_appliedSpeed = MOTOR_TURN_SPEED_PCT;
    if (s_turnDir < 0) motorsTurnLeft(MOTOR_TURN_SPEED_PCT);
    else               motorsTurnRight(MOTOR_TURN_SPEED_PCT);

    if (elapsed(s_turnMs)) {
      motorsStop();
      s_appliedSpeed = 0;
      subPhase(2);
    }
    return;
  }

  /* Parado: dejar asentar la medida y evaluar si ha salido. */
  if (elapsed(NAV_SETTLE_MS + 150)) {
    float df = ultraFront();
    if (!isnan(df) && df > NAV_PATH_CLEAR_CM) {
      messagesEmit(CAT_EXIT_FOUND);
      faceSetMood(FACE_HAPPY, 1500);
      memReset();
      s_mem.desperation = 0;
      enter(ST_EXPLORE);
      return;
    }

    s_mem.attempts++;
    if (s_mem.attempts >= NAV_MAX_ESCAPE_ATTEMPTS) enter(ST_RECOVER);
    else                                           enter(ST_CHECK_REAR);
  }
}

/**
 * Ultimo recurso: parar, respirar, mirar bien alrededor y cambiar de
 * estrategia por completo. Tambien se llega aqui por el timeout global,
 * para que nunca se quede dando vueltas indefinidamente.
 */
static void doRecover() {
  switch (s_sub) {
    case 0:
      motorsStop();
      s_appliedSpeed = 0;
      messagesEmitForced(CAT_STUCK);
      faceSetMood(FACE_BLOCKED, 2500);
      s_mem.desperation++;
      subPhase(1);
      break;

    case 1:
      if (elapsed(NAV_RECOVER_PAUSE_MS)) {
        neckLook(PAN_MIN_DEG + 5, TILT_CENTER_DEG);
        subPhase(2);
      }
      break;

    case 2:
      if (servosAtTarget(4.0f) || elapsed(1800)) {
        ultraResetFrontFilter();
        s_scanLeft = ultraFront();
        neckLook(PAN_MAX_DEG - 5, TILT_CENTER_DEG);
        subPhase(3);
      }
      break;

    case 3:
      if (servosAtTarget(4.0f) || elapsed(1800)) {
        ultraResetFrontFilter();
        s_scanRight = ultraFront();
        neckLook(PAN_CENTER_DEG, TILT_CENTER_DEG);
        subPhase(4);
      }
      break;

    case 4: {
      /* Estrategia distinta: retroceso largo si se puede. */
      float dr = ultraRear();
      if (!isnan(dr) && dr > NAV_REAR_CLEAR_CM && !elapsed(NAV_REVERSE_MS * 2)) {
        safeDrive(-MOTOR_REVERSE_SPEED_PCT, -MOTOR_REVERSE_SPEED_PCT);
      } else {
        motorsStop();
        /* Rotacion grande y hacia el lado contrario al ultimo intento. */
        s_turnDir = (s_mem.lastTurnDir != 0) ? (int8_t)-s_mem.lastTurnDir
                                             : ((random(2) == 0) ? -1 : 1);
        s_mem.lastTurnDir = s_turnDir;
        int angle = 120 + (int)random(0, 90);
        s_turnMs  = (uint32_t)(angle * TURN_MS_PER_DEG);
        subPhase(5);
      }
      break;
    }

    case 5:
      if (s_turnDir < 0) motorsTurnLeft(MOTOR_TURN_SPEED_PCT);
      else               motorsTurnRight(MOTOR_TURN_SPEED_PCT);
      if (elapsed(s_turnMs)) {
        motorsStop();
        memReset();                 /* borron y cuenta nueva */
        ultraResetFrontFilter();
        enter(ST_EXPLORE);
      }
      break;
  }
}

/* ==========================================================================
 * Bucle de la maquina de estados
 * ========================================================================*/
void navService() {
  /* --- 1. parada de emergencia: manda por encima de todo --------------- */
  if (s_emergency) {
    if (s_state != ST_STOPPED) enter(ST_STOPPED);
    motorsStop();
    s_appliedSpeed = 0;
    return;
  }

  /* --- 2. cambio de modo ---------------------------------------------- */
  if (s_modeChanged) {
    s_modeChanged = 0;
    motorsStop();
    memReset();
    messagesMode(s_mode == MODE_AUTONOMOUS);
    servosCenter(true);
    enter(s_mode == MODE_AUTONOMOUS ? ST_EXPLORE : ST_MANUAL);
  }

  /* --- 3. timeout global de atasco ------------------------------------- */
  if (s_mode == MODE_AUTONOMOUS && s_mem.trappedSinceMs &&
      (millis() - s_mem.trappedSinceMs) > NAV_STUCK_TIMEOUT_MS &&
      s_state != ST_RECOVER && s_state != ST_EXPLORE) {
    LOGW("Timeout global de escape: paso a RECOVER");
    enter(ST_RECOVER);
  }

  /* --- 4. estados ------------------------------------------------------ */
  switch (s_state) {

    case ST_BOOT:
      motorsStop();
      enter(ST_IDLE);
      break;

    case ST_IDLE:
      motorsStop();
      s_appliedSpeed = 0;
      if (s_mode == MODE_AUTONOMOUS) enter(ST_EXPLORE);
      else                           enter(ST_MANUAL);
      break;

    case ST_MANUAL:
      if (s_mode == MODE_AUTONOMOUS) { enter(ST_EXPLORE); break; }
      doManual();
      /* Charla ocasional cuando lleva un rato quieto. */
      if (!motorsMoving() && millis() - s_lastIdleChat > 45000) {
        s_lastIdleChat = millis();
        messagesIdleChat();
      }
      break;

    case ST_EXPLORE:
      if (s_mode == MODE_MANUAL) { motorsStop(); enter(ST_MANUAL); break; }
      doExplore();
      break;

    case ST_OBSTACLE_DETECTED: doObstacleDetected(); break;
    case ST_CHECK_REAR:        doCheckRear();        break;

    case ST_SCAN_LEFT:
      doScan(PAN_CENTER_DEG - NAV_SCAN_ANGLE_DEG, s_scanLeft, ST_SCAN_RIGHT);
      break;

    case ST_SCAN_RIGHT:
      doScan(PAN_CENTER_DEG + NAV_SCAN_ANGLE_DEG, s_scanRight, ST_ESCAPE_TURN);
      break;

    case ST_ESCAPE_TURN:    doDecideTurn();   break;
    case ST_ESCAPE_REVERSE: doEscapeReverse();break;
    case ST_RECOVER:        doRecover();      break;

    case ST_STOPPED:
      motorsStop();
      s_appliedSpeed = 0;
      break;

    default:
      enter(ST_IDLE);
      break;
  }

  /* --- 5. en modo autonomo, si el usuario suelta el cuello, se recentra */
  if (s_mode == MODE_AUTONOMOUS && s_state == ST_EXPLORE &&
      !servosUserHasControl() && FRONT_SENSOR_ON_NECK) {
    float df = ultraFront();
    if (!isnan(df) && df < NAV_OBSTACLE_SLOW_CM) {
      neckLook(PAN_CENTER_DEG, TILT_CENTER_DEG);
    }
  }
}
