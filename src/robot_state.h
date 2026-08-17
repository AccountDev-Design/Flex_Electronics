/**
 * robot_state.h - Estado compartido del robot.
 *
 * Este struct lo tocan TRES contextos de ejecucion distintos:
 *   - loop()          (core 1): sensores, navegacion, motores, OLED
 *   - tarea de IA     (core 0): camara e inferencia
 *   - tareas del HTTPD(core 0): peticiones web y WebSocket
 *
 * Por eso TODO acceso pasa por stateLock()/stateUnlock(). Las secciones
 * criticas deben ser cortisimas: copia y sal.
 */
#pragma once

#include <Arduino.h>
#include "config.h"

/* ---------------------------------------------------------------- modos --*/
enum RobotMode : uint8_t {
  MODE_MANUAL = 0,
  MODE_AUTONOMOUS
};

/* --------------------------------------------------- maquina de estados --*/
enum NavState : uint8_t {
  ST_BOOT = 0,
  ST_IDLE,
  ST_MANUAL,
  ST_EXPLORE,
  ST_OBSTACLE_DETECTED,
  ST_CHECK_REAR,
  ST_SCAN_LEFT,
  ST_SCAN_RIGHT,
  ST_ESCAPE_TURN,
  ST_ESCAPE_REVERSE,
  ST_RECOVER,
  ST_STOPPED,
  ST_COUNT
};

/* -------------------------------------------------- comandos de motores --*/
enum DriveCmd : uint8_t {
  DRIVE_STOP = 0,
  DRIVE_FORWARD,
  DRIVE_BACKWARD,
  DRIVE_LEFT,
  DRIVE_RIGHT
};

/* ------------------------------------------------------------- colores ---*/
enum ColorName : uint8_t {
  COL_UNKNOWN = 0,
  COL_RED, COL_GREEN, COL_BLUE, COL_YELLOW, COL_ORANGE,
  COL_PURPLE, COL_WHITE, COL_BLACK, COL_GRAY,
  COL_COUNT
};

const char *colorNameEs(ColorName c);

/* ------------------------------------------------ salud de subsistemas ---*/
struct HealthFlags {
  bool oled;
  bool camera;
  bool color;
  bool env;         /* DHT11 */
  bool usFront;
  bool usRear;
};

/* --------------------------------------------------------------- estado --*/
struct RobotState {
  /* --- modo y maquina de estados --- */
  RobotMode mode;
  NavState  nav;
  uint32_t  navEnteredMs;

  /* --- motores --- */
  uint8_t  speedPct;          /* slider del usuario, 0..100      */
  uint8_t  appliedSpeedPct;   /* lo que realmente se aplica      */
  DriveCmd drive;
  bool     emergencyStop;

  /* --- ultrasonidos (cm, NAN si no hay lectura valida) --- */
  float    distFront;
  float    distRear;
  uint32_t distFrontMs;
  uint32_t distRearMs;

  /* --- barrido del cuello --- */
  float    scanLeftCm;
  float    scanCenterCm;
  float    scanRightCm;

  /* --- cuello --- */
  int16_t  panDeg;
  int16_t  tiltDeg;
  bool     neckUserControl;

  /* --- ambiente --- */
  float    temperatureC;
  float    humidity;
  bool     envValid;

  /* --- color --- */
  ColorName detectedColor;
  uint16_t  colorR, colorG, colorB, colorC;
  bool      colorValid;

  /* --- camara / IA --- */
  char     detectedObject[24];   /* clave canonica: person, bottle, ... */
  float    detectionConfidence;  /* 0..1                                 */
  uint32_t lastDetectionTime;
  uint32_t aiFrames;
  uint8_t  aiFps10;              /* fps x10, para no usar float en la web */

  /* --- red --- */
  uint8_t  wifiClients;
  uint8_t  wsClients;

  /* --- anti-atasco (solo lectura desde la web) --- */
  uint8_t  escapeAttempts;
  int8_t   lastTurnDir;          /* -1 izquierda, +1 derecha, 0 ninguno */

  /* --- salud --- */
  HealthFlags health;

  uint32_t upSeconds;
};

extern RobotState g_state;

void        stateInit();
void        stateLock();
void        stateUnlock();
/** Copia atomica del estado completo (para telemetria). */
void        stateSnapshot(RobotState &out);

const char *navStateName(NavState s);
const char *modeName(RobotMode m);

/** Guarda helper RAII para no olvidar nunca el unlock. */
class StateGuard {
public:
  StateGuard()  { stateLock(); }
  ~StateGuard() { stateUnlock(); }
};
