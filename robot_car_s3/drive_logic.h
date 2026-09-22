/**
 * drive_logic.h - Logica de traccion, SIN hardware.
 *
 * Aqui vive todo lo que decide que duty debe tener cada canal: rampas de
 * aceleracion, modo de frenado (friccion simulada / inercia), paso por cero
 * al cambiar de sentido, parada de emergencia y failsafe por perdida de
 * comunicacion.
 *
 * No incluye Arduino.h ni toca un solo GPIO a proposito: asi esta misma
 * clase se compila y se prueba en el PC (tools/host_tests/car/). Quien
 * escribe en el L298N es motors.cpp.
 *
 * Todas las llamadas reciben el tiempo actual en ms como parametro: la
 * clase no llama a millis(), y por eso se puede simular.
 */
#pragma once

#include <stdint.h>

/** Comando de movimiento. Son los 5 botones del panel, nada mas. */
enum DriveCmd : uint8_t {
  DRIVE_STOP = 0,
  DRIVE_FORWARD,
  DRIVE_BACKWARD,
  DRIVE_LEFT,
  DRIVE_RIGHT
};

/** Que hace el carrito cuando se suelta el control. */
enum BrakeMode : uint8_t {
  BRAKE_FRICTION = 0,   /* "Friccion simulada": rampa de bajada del PWM   */
  BRAKE_COAST    = 1    /* "Sin friccion / Inercia": se corta el PWM      */
};

/** Por que estamos parados. Distinguirlo es un requisito de seguridad. */
enum StopCause : uint8_t {
  STOP_NONE = 0,        /* no estamos parados                             */
  STOP_RELEASED,        /* el usuario solto el control / mando STOP       */
  STOP_COMM_LOST,       /* se acabo el tiempo sin ordenes: failsafe       */
  STOP_EMERGENCY        /* boton de parada de emergencia                  */
};

/** Parametros de ajuste. Vienen de car_config.h. */
struct DriveTuning {
  uint16_t maxDuty;        /* tope absoluto del PWM (255 con 8 bits)      */
  uint16_t minDuty;        /* por debajo el motor no arranca              */
  uint16_t accelPerS;      /* rampa de subida,  duty por segundo          */
  uint16_t frictionPerS;   /* rampa de bajada,  duty por segundo          */
  uint16_t reversePerS;    /* paso por cero al invertir, duty por segundo */
  uint16_t turnScalePct;   /* % de velocidad al girar sobre el eje        */
  uint16_t cmdTimeoutMs;   /* failsafe: ms sin ordenes -> parada          */
};

class DriveLogic {
 public:
  /** Deja el carrito parado y listo. Llamar antes que nada. */
  void begin(const DriveTuning &tuning, uint32_t nowMs);

  /* ---- entradas del usuario ---------------------------------------- */

  /** Nueva orden de movimiento. Tambien renueva el failsafe. */
  void command(DriveCmd cmd, uint32_t nowMs);

  /**
   * Latido del navegador. Renueva el failsafe SOLO si el carrito esta
   * parado: mientras rueda, unicamente una orden de movimiento real
   * mantiene vivo el permiso para moverse.
   */
  void heartbeat(uint32_t nowMs);

  /** Tope de velocidad, 0..maxDuty. Se aplica en caliente. */
  void setSpeedLimit(uint16_t duty);

  /** Cambia de modo de frenado. No reinicia nada: se aplica en caliente. */
  void setBrakeMode(BrakeMode mode);

  /** Ajusta la rampa del modo friccion (duty/s). 0 = deja la actual. */
  void setFrictionRate(uint16_t dutyPerS);

  /** Corta el PWM en el acto y bloquea el movimiento hasta resume(). */
  void emergencyStop(uint32_t nowMs);

  /** Levanta la parada de emergencia. El carrito sigue parado. */
  void resume(uint32_t nowMs);

  /* ---- motor del sistema ------------------------------------------- */

  /**
   * Avanza las rampas y comprueba el failsafe.
   * Llamar periodicamente (cada MOTOR_SERVICE_MS) desde el bucle principal.
   */
  void update(uint32_t nowMs);

  /* ---- salidas ------------------------------------------------------ */

  int16_t   left()       const { return m_outLeft;  }   /* -255..255 */
  int16_t   right()      const { return m_outRight; }
  DriveCmd  activeCmd()  const { return m_cmd; }
  StopCause stopCause()  const { return m_stop; }
  BrakeMode brakeMode()  const { return m_mode; }
  uint16_t  speedLimit() const { return m_speedLimit; }
  uint16_t  frictionRate() const { return m_tune.frictionPerS; }
  bool      emergency()  const { return m_emergency; }
  bool      commLost()   const { return m_stop == STOP_COMM_LOST; }
  bool      moving()     const { return m_outLeft != 0 || m_outRight != 0; }

  /** Edad de la ultima orden valida, en ms. Para la telemetria. */
  uint32_t  commandAge(uint32_t nowMs) const { return nowMs - m_lastCmdMs; }

 private:
  void targetsFor(DriveCmd cmd, int16_t &tl, int16_t &tr) const;
  float rampAxis(float cur, float target, float dtMs) const;

  DriveTuning m_tune       = {255, 0, 400, 700, 900, 100, 600};
  DriveCmd    m_cmd        = DRIVE_STOP;
  StopCause   m_stop       = STOP_RELEASED;
  BrakeMode   m_mode       = BRAKE_FRICTION;
  bool        m_emergency  = false;

  uint16_t    m_speedLimit = 0;
  float       m_curLeft    = 0.0f;
  float       m_curRight   = 0.0f;
  int16_t     m_outLeft    = 0;
  int16_t     m_outRight   = 0;

  uint32_t    m_lastCmdMs  = 0;
  uint32_t    m_lastUpdMs  = 0;
};
