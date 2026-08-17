#include "robot_state.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

RobotState g_state;

static SemaphoreHandle_t s_mutex = nullptr;

void stateInit() {
  /* Recursivo: permite que una funcion con lock llame a otra con lock. */
  s_mutex = xSemaphoreCreateRecursiveMutex();

  memset(&g_state, 0, sizeof(g_state));
  g_state.mode          = MODE_MANUAL;
  g_state.nav           = ST_BOOT;
  g_state.navEnteredMs  = millis();
  g_state.speedPct      = MOTOR_DEFAULT_SPEED_PCT;
  g_state.drive         = DRIVE_STOP;
  g_state.distFront     = NAN;
  g_state.distRear      = NAN;
  g_state.scanLeftCm    = NAN;
  g_state.scanCenterCm  = NAN;
  g_state.scanRightCm   = NAN;
  g_state.panDeg        = PAN_CENTER_DEG;
  g_state.tiltDeg       = TILT_CENTER_DEG;
  g_state.temperatureC  = NAN;
  g_state.humidity      = NAN;
  g_state.detectedColor = COL_UNKNOWN;
  strcpy(g_state.detectedObject, "none");
}

void stateLock() {
  if (s_mutex) xSemaphoreTakeRecursive(s_mutex, portMAX_DELAY);
}

void stateUnlock() {
  if (s_mutex) xSemaphoreGiveRecursive(s_mutex);
}

void stateSnapshot(RobotState &out) {
  StateGuard g;
  out = g_state;
}

const char *navStateName(NavState s) {
  switch (s) {
    case ST_BOOT:              return "BOOT";
    case ST_IDLE:              return "IDLE";
    case ST_MANUAL:            return "MANUAL";
    case ST_EXPLORE:           return "EXPLORE";
    case ST_OBSTACLE_DETECTED: return "OBSTACULO";
    case ST_CHECK_REAR:        return "MIRANDO ATRAS";
    case ST_SCAN_LEFT:         return "MIRANDO IZQ";
    case ST_SCAN_RIGHT:        return "MIRANDO DER";
    case ST_ESCAPE_TURN:       return "GIRANDO";
    case ST_ESCAPE_REVERSE:    return "RETROCEDIENDO";
    case ST_RECOVER:           return "REPLANTEANDO";
    case ST_STOPPED:           return "DETENIDO";
    default:                   return "?";
  }
}

const char *modeName(RobotMode m) {
  return (m == MODE_AUTONOMOUS) ? "AUTONOMO" : "MANUAL";
}

const char *colorNameEs(ColorName c) {
  switch (c) {
    case COL_RED:    return "rojo";
    case COL_GREEN:  return "verde";
    case COL_BLUE:   return "azul";
    case COL_YELLOW: return "amarillo";
    case COL_ORANGE: return "naranja";
    case COL_PURPLE: return "morado";
    case COL_WHITE:  return "blanco";
    case COL_BLACK:  return "negro";
    case COL_GRAY:   return "gris";
    default:         return "desconocido";
  }
}
