/* Simulador: mundo 2D + stubs de todos los modulos que usa navigation.cpp */
#include "Arduino.h"
#include "config.h"
#include "robot_state.h"
#include "motors.h"
#include "ultrasonic.h"
#include "servos.h"
#include "messages.h"
#include "oled_face.h"
#include "camera_ai.h"
#include "world.h"
#include <vector>
#include <string>

uint32_t g_simMillis = 0;
World    g_world;

/* ----------------------------------------------------------- mundo ------*/
static float rayToWalls(float x, float y, float thDeg) {
  float th = thDeg * (float)M_PI / 180.0f;
  float dx = cosf(th), dy = sinf(th);
  float best = 1e9f;
  /* paredes de la sala [0,W]x[0,H] */
  if (dx > 1e-6f) best = fminf(best, (g_world.W - x) / dx);
  if (dx < -1e-6f) best = fminf(best, (0 - x) / dx);
  if (dy > 1e-6f) best = fminf(best, (g_world.H - y) / dy);
  if (dy < -1e-6f) best = fminf(best, (0 - y) / dy);
  /* cajas */
  for (auto &b : g_world.boxes) {
    float t0 = 0.0f, t1 = best;
    if (fabsf(dx) < 1e-6f) { if (x < b.x0 || x > b.x1) continue; }
    else {
      float ta = (b.x0 - x) / dx, tb = (b.x1 - x) / dx;
      if (ta > tb) std::swap(ta, tb);
      t0 = fmaxf(t0, ta); t1 = fminf(t1, tb);
    }
    if (fabsf(dy) < 1e-6f) { if (y < b.y0 || y > b.y1) continue; }
    else {
      float ta = (b.y0 - y) / dy, tb = (b.y1 - y) / dy;
      if (ta > tb) std::swap(ta, tb);
      t0 = fmaxf(t0, ta); t1 = fminf(t1, tb);
    }
    if (t0 <= t1 && t1 > 0 && t0 < best) best = fmaxf(t0, 0.0f);
  }
  return best;
}

void worldStep(float dtSec) {
  /* modelo cinematico: v y omega a partir de las dos ruedas */
  float v  = (g_world.mL + g_world.mR) * 0.5f * 0.4167f;   /* cm/s   */
  float w  = (g_world.mR - g_world.mL) * 0.5f * 2.15f;     /* grados/s */
  g_world.th += w * dtSec;
  while (g_world.th >= 360) g_world.th -= 360;
  while (g_world.th < 0)    g_world.th += 360;
  /* Solo hay riesgo de choque si de verdad se TRASLADA. Girar sobre el
   * propio eje pegado a una pared no es chocar. Y la holgura se mide en la
   * direccion real del movimiento, que al retroceder es la de atras. */
  if (fabsf(v) > 0.01f) {
    float travelDir = (v > 0) ? g_world.th : g_world.th + 180.0f;
    float clear = rayToWalls(g_world.x, g_world.y, travelDir);
    if (clear > 6.0f) {
      g_world.x += v * dtSec * cosf(g_world.th * (float)M_PI / 180.0f);
      g_world.y += v * dtSec * sinf(g_world.th * (float)M_PI / 180.0f);
    } else {
      g_world.collisions++;
    }
  }

  float ddx=g_world.x-g_world.sx, ddy=g_world.y-g_world.sy;
  float dd=sqrtf(ddx*ddx+ddy*ddy);
  if (dd > g_world.maxDist) g_world.maxDist = dd;
  float dfNow = rayToWalls(g_world.x, g_world.y, g_world.th);
  if (dfNow < g_world.minFrontSeen) g_world.minFrontSeen = dfNow;
}

/* ------------------------------------------------------- ultrasonidos ---*/
static float s_panDeg = PAN_CENTER_DEG, s_tiltDeg = TILT_CENTER_DEG;
static float s_panTgt = PAN_CENTER_DEG, s_tiltTgt = TILT_CENTER_DEG;
static bool  s_filterReset = false;
static uint32_t s_cycles = 0, s_lastCycleMs = 0;

float ultraFront() {
  if (s_filterReset) return NAN;
  float off = s_panDeg - PAN_CENTER_DEG;      /* sensor montado en el cuello */
  float d = rayToWalls(g_world.x, g_world.y, g_world.th + off);
  return (d > US_MAX_VALID_CM) ? NAN : d;
}
float ultraRear() {
  float d = rayToWalls(g_world.x, g_world.y, g_world.th + 180.0f);
  return (d > US_MAX_VALID_CM) ? NAN : d;
}
bool  ultraFrontHealthy() { return true; }
bool  ultraRearHealthy()  { return true; }
float ultraFrontRaw()     { return ultraFront(); }
void  ultraResetFrontFilter() { s_filterReset = true; s_lastCycleMs = g_simMillis; }
uint32_t ultraCycles()    { return s_cycles; }
void  ultraInit() {}
void  ultraService() {
  if (g_simMillis - s_lastCycleMs >= 70) {
    s_lastCycleMs = g_simMillis;
    s_cycles++;
    s_filterReset = false;             /* ya hay medidas frescas */
  }
}

/* ------------------------------------------------------------ motores ---*/
void motorsPreInit() {}
void motorsInit() {}
void motorsService() {}
void motorsDrive(int l, int r) { g_world.mL = (float)l; g_world.mR = (float)r; }
void motorsStop() { g_world.mL = g_world.mR = 0; }
void motorsEmergencyStop() { motorsStop(); }
void motorsForward(uint8_t s)  { motorsDrive(s, s); }
void motorsBackward(uint8_t s) { motorsDrive(-s, -s); }
void motorsTurnLeft(uint8_t s) { motorsDrive(-s, s); }
void motorsTurnRight(uint8_t s){ motorsDrive(s, -s); }
bool motorsMoving() { return g_world.mL != 0 || g_world.mR != 0; }
int  motorsCurrentLeft()  { return (int)g_world.mL; }
int  motorsCurrentRight() { return (int)g_world.mR; }

/* ------------------------------------------------------------- servos ---*/
void servosInit() {}
void servosService() {
  float step = NECK_AUTO_SLEW_DPS * 0.01f;
  float d = s_panTgt - s_panDeg;
  s_panDeg += (fabsf(d) <= step) ? d : (d > 0 ? step : -step);
  d = s_tiltTgt - s_tiltDeg;
  s_tiltDeg += (fabsf(d) <= step) ? d : (d > 0 ? step : -step);
}
void servosSetJoystick(int, int) {}
void servosReleaseJoystick() {}
bool servosAutoTarget(int p, int t) {
  s_panTgt = constrain(p, PAN_MIN_DEG, PAN_MAX_DEG);
  s_tiltTgt = constrain(t, TILT_MIN_DEG, TILT_MAX_DEG);
  return true;
}
void servosCenter(bool) { s_panTgt = PAN_CENTER_DEG; s_tiltTgt = TILT_CENTER_DEG; }
bool servosUserHasControl() { return false; }
bool servosAtTarget(float tol) {
  return fabsf(s_panTgt - s_panDeg) <= tol && fabsf(s_tiltTgt - s_tiltDeg) <= tol;
}
int servosPanDeg()     { return (int)lroundf(s_panDeg); }
int servosTiltDeg()    { return (int)lroundf(s_tiltDeg); }
int servosPanTarget()  { return (int)lroundf(s_panTgt); }
int servosTiltTarget() { return (int)lroundf(s_tiltTgt); }
float servosPanNorm()  { return 0; }
float servosTiltNorm() { return 0; }

/* ----------------------------------------------------------- mensajes ---*/
std::vector<std::string> g_saidMsgs;
std::vector<int>         g_scanDirs;
void messagesInit() {}
bool messagesEmit(MsgCategory c) { g_saidMsgs.push_back("cat" + std::to_string((int)c)); return true; }
bool messagesEmitForced(MsgCategory c) { return messagesEmit(c); }
bool messagesObjectSeen(const char*, float, float) { return true; }
bool messagesColorReport(ColorName, float) { return true; }
bool messagesTemperature(float, bool) { return true; }
bool messagesHumidity(float, bool) { return true; }
bool messagesScanDecision(int8_t d, float, float) { g_scanDirs.push_back(d); return true; }
bool messagesCritical(const char*) { return true; }
bool messagesMode(bool) { return true; }
bool messagesIdleChat() { return true; }
const char* objectNounEs(const char*) { return "algo"; }
uint8_t messagesPickVariant(MsgCategory, uint8_t n) { return (uint8_t)random(n); }
void messagesSetExternalProvider(ExternalPhraseFn) {}

/* --------------------------------------------------------------- cara ---*/
void faceInit() {}
void faceService() {}
bool faceSay(const char*, MsgPriority, FaceMood) { return true; }
void faceSetMood(FaceMood, uint32_t) {}
FaceMood faceMood() { return FACE_NORMAL; }
bool faceIsTalking() { return false; }
void faceClearMessages() {}
void faceSetGaze(float, float) {}
void faceBootScreen(const char*, const char*, const char*) {}
void faceEndBoot() {}

/* ------------------------------------------------------------- camara ---*/
bool cameraInit() { return false; }
bool cameraOk()   { return false; }
void aiStart() {}
bool aiTakeEvent(char*, size_t, float&) { return false; }
void aiCurrent(char* l, size_t n, float& c, uint32_t& m) {
  strncpy(l, "none", n); c = 0; m = 0;
}
const char* aiBackendName() { return "sim"; }
uint8_t  aiFps10() { return 0; }
uint32_t aiFrameCount() { return 0; }
bool cameraStreamFrame(uint8_t**, size_t*) { return false; }
void cameraStreamFree(uint8_t*) {}

/* -------------------------------------------------------- robot_state ---*/
RobotState g_state;
void stateInit() {}
void stateLock() {}
void stateUnlock() {}
void stateSnapshot(RobotState& o) { o = g_state; }
const char* modeName(RobotMode m) { return m == MODE_AUTONOMOUS ? "AUTONOMO" : "MANUAL"; }
const char* colorNameEs(ColorName) { return "?"; }
const char* navStateName(NavState s) {
  static const char* n[] = {"BOOT","IDLE","MANUAL","EXPLORE","OBSTACLE",
                            "CHECK_REAR","SCAN_LEFT","SCAN_RIGHT","ESCAPE_TURN",
                            "ESCAPE_REVERSE","RECOVER","STOPPED"};
  return (s < ST_COUNT) ? n[s] : "?";
}
