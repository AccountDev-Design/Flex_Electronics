#include "drive_logic.h"

#include <math.h>

/* Limites de cordura de las rampas (duty/s). Los limites "de producto"
 * (los que ofrece el panel web) estan en car_config.h; estos son solo para
 * que un valor absurdo llegado por la red no rompa la logica. */
static const float  RATE_HARD_MIN = 50.0f;
static const float  RATE_HARD_MAX = 4000.0f;
/* Si el bucle principal se retrasa mucho no damos un salto gigante de
 * rampa: se trata como si hubieran pasado 250 ms. */
static const uint32_t MAX_DT_MS   = 250;

/* ==========================================================================
 * Utilidades
 * ========================================================================*/
static inline float moveToward(float cur, float target, float step) {
  if (cur < target) {
    cur += step;
    if (cur > target) cur = target;
  } else if (cur > target) {
    cur -= step;
    if (cur < target) cur = target;
  }
  return cur;
}

static inline int16_t quantize(float v, uint16_t maxDuty) {
  const float lim = (float)maxDuty;
  if (v >  lim) v =  lim;
  if (v < -lim) v = -lim;
  return (int16_t)lroundf(v);
}

/* ==========================================================================
 * Ciclo de vida
 * ========================================================================*/
void DriveLogic::begin(const DriveTuning &tuning, uint32_t nowMs) {
  m_tune = tuning;
  if (m_tune.maxDuty == 0)      m_tune.maxDuty = 255;
  if (m_tune.turnScalePct == 0) m_tune.turnScalePct = 100;
  if (m_tune.turnScalePct > 100) m_tune.turnScalePct = 100;
  if (m_tune.minDuty > m_tune.maxDuty) m_tune.minDuty = m_tune.maxDuty;

  m_cmd       = DRIVE_STOP;
  m_stop      = STOP_RELEASED;
  m_mode      = BRAKE_FRICTION;
  m_emergency = false;
  /* Arranca con el tope de velocidad a cero: hasta que alguien no pida una
   * velocidad explicitamente, ninguna orden puede mover el carrito. */
  m_speedLimit = 0;
  m_curLeft = m_curRight = 0.0f;
  m_outLeft = m_outRight = 0;
  m_lastCmdMs = nowMs;
  m_lastUpdMs = nowMs;
}

/* ==========================================================================
 * Entradas
 * ========================================================================*/
void DriveLogic::command(DriveCmd cmd, uint32_t nowMs) {
  m_lastCmdMs = nowMs;            /* toda orden valida renueva el failsafe */

  if (m_emergency) {
    /* Con la emergencia activa se aceptan ordenes (y se renueva el
     * failsafe) pero no se mueve nada hasta resume(). */
    m_cmd  = DRIVE_STOP;
    m_stop = STOP_EMERGENCY;
    return;
  }

  m_cmd  = cmd;
  m_stop = (cmd == DRIVE_STOP) ? STOP_RELEASED : STOP_NONE;
}

void DriveLogic::heartbeat(uint32_t nowMs) {
  /* Un latido NO mantiene vivo un movimiento: si el carrito esta rodando,
   * solo una orden de movimiento de verdad renueva el failsafe. Si no fuera
   * asi, un panel que sigue haciendo ping mientras se pierden los paquetes
   * de direccion dejaria el carrito avanzando sin que nadie lo mande. */
  if (m_cmd != DRIVE_STOP) return;

  m_lastCmdMs = nowMs;
  /* Tras una perdida de comunicacion el latido solo limpia el aviso; el
   * movimiento no vuelve hasta que llegue una orden nueva. */
  if (m_stop == STOP_COMM_LOST) m_stop = STOP_RELEASED;
}

void DriveLogic::setSpeedLimit(uint16_t duty) {
  m_speedLimit = (duty > m_tune.maxDuty) ? m_tune.maxDuty : duty;
}

void DriveLogic::setBrakeMode(BrakeMode mode) {
  m_mode = mode;
}

void DriveLogic::setFrictionRate(uint16_t dutyPerS) {
  float r = (float)dutyPerS;
  if (r < RATE_HARD_MIN) r = RATE_HARD_MIN;
  if (r > RATE_HARD_MAX) r = RATE_HARD_MAX;
  m_tune.frictionPerS = (uint16_t)r;
}

void DriveLogic::emergencyStop(uint32_t nowMs) {
  m_emergency = true;
  m_cmd       = DRIVE_STOP;
  m_stop      = STOP_EMERGENCY;
  m_curLeft   = 0.0f;
  m_curRight  = 0.0f;
  m_outLeft   = 0;
  m_outRight  = 0;
  m_lastCmdMs = nowMs;
}

void DriveLogic::resume(uint32_t nowMs) {
  m_emergency = false;
  m_cmd       = DRIVE_STOP;
  m_stop      = STOP_RELEASED;
  m_lastCmdMs = nowMs;
}

/* ==========================================================================
 * Consignas
 * ========================================================================*/
void DriveLogic::targetsFor(DriveCmd cmd, int16_t &tl, int16_t &tr) const {
  tl = 0;
  tr = 0;
  if (m_speedLimit == 0) return;

  /* Por debajo de minDuty el motor zumba pero no gira: se sube al minimo
   * util. Esto afecta solo a la CONSIGNA; la rampa de frenado si baja
   * hasta cero. */
  uint16_t straight = m_speedLimit;
  if (straight < m_tune.minDuty) straight = m_tune.minDuty;

  uint16_t turn = (uint16_t)(((uint32_t)straight * m_tune.turnScalePct) / 100u);
  if (turn < m_tune.minDuty) turn = m_tune.minDuty;

  switch (cmd) {
    case DRIVE_FORWARD:  tl =  (int16_t)straight; tr =  (int16_t)straight; break;
    case DRIVE_BACKWARD: tl = -(int16_t)straight; tr = -(int16_t)straight; break;
    /* Giro sobre el propio eje: un lado adelante y el otro atras. */
    case DRIVE_LEFT:     tl = -(int16_t)turn;     tr =  (int16_t)turn;     break;
    case DRIVE_RIGHT:    tl =  (int16_t)turn;     tr = -(int16_t)turn;     break;
    case DRIVE_STOP:
    default:             break;
  }
}

float DriveLogic::rampAxis(float cur, float target, float dtMs) const {
  if (cur == target) return target;

  const float secs    = dtMs / 1000.0f;
  const float accel   = (float)m_tune.accelPerS    * secs;
  const float decel   = (float)m_tune.frictionPerS * secs;
  const float reverse = (float)m_tune.reversePerS  * secs;

  const bool opposed = (cur > 0.0f && target < 0.0f) ||
                       (cur < 0.0f && target > 0.0f);

  /* 1. Cambio de sentido: NUNCA se salta de + a -. Primero se baja a cero,
   *    y hasta la vuelta siguiente no se empieza a tirar del otro lado.
   *    Esto vale tambien en modo inercia: proteger el puente H y la
   *    transmision no es opcional. */
  if (opposed) return moveToward(cur, 0.0f, reverse);

  /* 2. Se ha soltado el control. */
  if (target == 0.0f) {
    if (m_mode == BRAKE_COAST) return 0.0f;    /* inercia: PWM fuera */
    return moveToward(cur, 0.0f, decel);       /* friccion simulada  */
  }

  /* 3. Acelerar (incluye arrancar desde cero). */
  if (fabsf(target) > fabsf(cur)) return moveToward(cur, target, accel);

  /* 4. Bajar de velocidad sin llegar a parar (el slider ha bajado). */
  if (m_mode == BRAKE_COAST) return target;
  return moveToward(cur, target, decel);
}

/* ==========================================================================
 * Motor del sistema
 * ========================================================================*/
void DriveLogic::update(uint32_t nowMs) {
  uint32_t dt = nowMs - m_lastUpdMs;      /* resta sin signo: tolera el
                                             desbordamiento de millis()   */
  m_lastUpdMs = nowMs;
  if (dt > MAX_DT_MS) dt = MAX_DT_MS;

  /* --- Failsafe de comunicacion -----------------------------------------
   * Se acabo el tiempo sin ordenes: corte inmediato, sin rampa y sin
   * importar el modo de frenado. Un carrito que se ha quedado sin mando no
   * "se desliza suavemente": se para. Queda marcado como STOP_COMM_LOST,
   * que es un estado distinto de "el usuario ha soltado el boton". */
  if (!m_emergency && m_cmd != DRIVE_STOP &&
      (nowMs - m_lastCmdMs) > m_tune.cmdTimeoutMs) {
    m_cmd      = DRIVE_STOP;
    m_stop     = STOP_COMM_LOST;
    m_curLeft  = 0.0f;
    m_curRight = 0.0f;
  }

  if (m_emergency) {
    m_curLeft  = 0.0f;
    m_curRight = 0.0f;
  } else if (dt > 0) {
    int16_t tl = 0, tr = 0;
    targetsFor(m_cmd, tl, tr);
    m_curLeft  = rampAxis(m_curLeft,  (float)tl, (float)dt);
    m_curRight = rampAxis(m_curRight, (float)tr, (float)dt);
  }

  m_outLeft  = quantize(m_curLeft,  m_tune.maxDuty);
  m_outRight = quantize(m_curRight, m_tune.maxDuty);
}
