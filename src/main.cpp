/**
 * main.cpp - Robot / Carro Inteligente con IA sobre ESP32-S3 N16R8
 *
 * loop() NO lleva logica: es solo un planificador. Cada subsistema tiene su
 * propia funcion service() que avanza un poquito y devuelve el control
 * enseguida. No hay ni un delay() ni un while() esperando a un sensor, asi
 * que mientras el robot esquiva un obstaculo el servidor web sigue
 * respondiendo, la OLED sigue animandose y los servos sigue moviendose.
 *
 * Reparto entre nucleos:
 *   core 1 (loop)  -> sensores, navegacion, motores, servos, OLED
 *   core 0         -> WiFi, servidor web y la tarea de vision (prioridad 1)
 *
 * Orden de autoridad: STOP de emergencia > sensores de seguridad >
 * maquina de estados > IA de la camara.
 */
#include <Arduino.h>
#include <Wire.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "robot_state.h"
#include "motors.h"
#include "ultrasonic.h"
#include "servos.h"
#include "color_sensor.h"
#include "environment_sensor.h"
#include "oled_driver.h"
#include "oled_face.h"
#include "messages.h"
#include "camera_ai.h"
#include "navigation.h"
#include "web_server.h"

static uint32_t s_lastStateSync = 0;
static uint8_t  s_lastStations  = 0;

/* ==========================================================================
 * Utilidades de arranque
 * ==========================================================================*/

/**
 * Mantiene vivos los subsistemas criticos durante un rato del arranque.
 * Es lo mas parecido a un delay() que hay en todo el firmware, pero sigue
 * refrescando la pantalla y sigue moviendo los servos poco a poco.
 */
static void pumpFor(uint32_t ms) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    motorsService();
    servosService();
    ultraService();
    faceService();
    delay(2);                       /* cede CPU al WiFi y al IDLE */
  }
}

static void scanI2C() {
  uint8_t found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      LOGI("  I2C: dispositivo en 0x%02X", a);
      found++;
    }
  }
  if (!found) LOGW("  I2C: no se encontro ningun dispositivo");
}

/* ==========================================================================
 * setup()
 * ==========================================================================*/
void setup() {
  /* --- 1. LO PRIMERO: motores a cero ---------------------------------- */
  /* Antes que cualquier otra cosa, para que el robot no pueda arrancar
   * nunca con las ruedas girando. */
  motorsPreInit();

#if DEBUG_SERIAL
  Serial.begin(115200);
#endif

  stateInit();
  LOGI("=====================================");
  LOGI(" %s  v%s", ROBOT_NAME, FIRMWARE_VERSION);
  LOGI(" PSRAM: %s  (%u KB libres)",
       psramFound() ? "si" : "no", (unsigned)(ESP.getFreePsram() / 1024));
  LOGI("=====================================");

  /* --- 2. motores (PWM) ------------------------------------------------ */
  motorsInit();
  motorsStop();

  /* --- 3. bus I2C ------------------------------------------------------ */
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ_HZ);
  scanI2C();

  /* --- 4. OLED --------------------------------------------------------- */
  bool oledOk = oledInit();
  faceInit();
  messagesInit();
  faceBootScreen(ROBOT_NAME, "", FIRMWARE_VERSION);
  pumpFor(900);

  /* --- 5. cuello: centrado suave --------------------------------------- */
  faceBootScreen("INICIANDO", "cuello", "");
  servosInit();
  servosCenter(true);
  pumpFor(700);                     /* deja que los SG90 lleguen al centro */

  /* --- 6. sensores ----------------------------------------------------- */
  faceBootScreen("INICIANDO", "sensores", "");
  ultraInit();
  bool colorOk = colorInit();
  envInit();
  pumpFor(500);

  /* --- 7. camara ------------------------------------------------------- */
  faceBootScreen("INICIANDO", "camara", "");
  bool camOk = cameraInit();
  aiStart();
  pumpFor(300);

  /* --- 8. WiFi propio (SoftAP) ----------------------------------------- */
  faceBootScreen("Creando", "WiFi...", "");
  pumpFor(200);
  bool wifiOk = webInit();

  /* --- 9. resultado ---------------------------------------------------- */
  if (wifiOk) {
    faceBootScreen("WiFi listo", AP_SSID, webIP().toString().c_str());
  } else {
    faceBootScreen("WiFi", "ERROR", "sigo en autonomo");
  }
  pumpFor(2600);

  /* --- 10. estado de salud + cara -------------------------------------- */
  {
    StateGuard g;
    g_state.health.oled    = oledOk;
    g_state.health.camera  = camOk;
    g_state.health.color   = colorOk;
    g_state.health.env     = true;
    g_state.health.usFront = true;
    g_state.health.usRear  = true;
  }

  navInit();
  faceEndBoot();
  faceSetMood(FACE_HAPPY, 2000);

  LOGI("Arranque completo. OLED=%d camara=%d color=%d wifi=%d",
       oledOk, camOk, colorOk, wifiOk);

#if ENABLE_TASK_WDT
  /* El perro guardian vigila el bucle principal: si algun subsistema se
   * quedara colgado, el robot se reinicia en vez de quedarse tieso. */
  #if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_config_t wdt;
    wdt.timeout_ms     = WDT_TIMEOUT_S * 1000;
    wdt.idle_core_mask = 0;          /* solo vigilamos nuestras tareas */
    wdt.trigger_panic  = true;
    esp_task_wdt_reconfigure(&wdt);
  #else
    esp_task_wdt_init(WDT_TIMEOUT_S, true);
  #endif
  esp_task_wdt_add(NULL);
#endif
}

/* ==========================================================================
 * Sincronizacion del estado compartido (solo para telemetria y depuracion)
 * ==========================================================================*/
static void syncState() {
  char     label[20];
  float    conf;
  uint32_t detMs;
  aiCurrent(label, sizeof(label), conf, detMs);

  float sl, sc, sr;
  navScanDistances(sl, sc, sr);

  StateGuard g;
  g_state.mode          = navGetMode();
  g_state.nav           = navGetState();
  g_state.speedPct      = navGetSpeed();
  g_state.appliedSpeedPct = navAppliedSpeed();
  g_state.emergencyStop = (navGetState() == ST_STOPPED);

  g_state.distFront     = ultraFront();
  g_state.distRear      = ultraRear();
  g_state.scanLeftCm    = sl;
  g_state.scanCenterCm  = sc;
  g_state.scanRightCm   = sr;

  g_state.panDeg          = servosPanDeg();
  g_state.tiltDeg         = servosTiltDeg();
  g_state.neckUserControl = servosUserHasControl();

  g_state.temperatureC  = envTemperatureC();
  g_state.humidity      = envHumidity();
  g_state.envValid      = envValid();

  g_state.detectedColor = colorLast();
  g_state.colorValid    = colorHealthy();
  colorRaw(g_state.colorR, g_state.colorG, g_state.colorB, g_state.colorC);

  strncpy(g_state.detectedObject, label, sizeof(g_state.detectedObject) - 1);
  g_state.detectedObject[sizeof(g_state.detectedObject) - 1] = 0;
  g_state.detectionConfidence = conf;
  g_state.lastDetectionTime   = detMs;
  g_state.aiFps10             = aiFps10();
  g_state.aiFrames            = aiFrameCount();

  g_state.wifiClients   = webStationCount();
  g_state.wsClients     = webWsClients();
  g_state.escapeAttempts= navEscapeAttempts();
  g_state.lastTurnDir   = navLastTurnDir();
  g_state.upSeconds     = millis() / 1000;

  g_state.health.camera  = cameraOk();
  g_state.health.color   = colorHealthy();
  g_state.health.env     = envHealthy();
  g_state.health.usFront = ultraFrontHealthy();
  g_state.health.usRear  = ultraRearHealthy();
  g_state.health.oled    = oledPresent();
}

/* ==========================================================================
 * Eventos que solo pueden atenderse desde el hilo principal
 * ==========================================================================*/
static void handleWebActions() {
  uint32_t acts = webTakeActions();
  if (!acts) return;

  /* Estas funciones acaban escribiendo en la OLED, por eso NO se llaman
   * desde las tareas del servidor web: se hacen aqui, en un solo hilo. */
  if (acts & WACT_SAY_COLOR) messagesColorReport(colorLast(), colorConfidence());
  if (acts & WACT_SAY_TEMP)  messagesTemperature(envTemperatureC(), envValid());
  if (acts & WACT_SAY_HUM)   messagesHumidity(envHumidity(), envValid());
}

static void handleAiEvents() {
  char  label[20];
  float conf;
  if (!aiTakeEvent(label, sizeof(label), conf)) return;
  if (!strcmp(label, "none")) return;

  /* Fusion con el ultrasonido: la frase cambia segun lo cerca que este.
   * Ojo: esto SOLO habla. Frenar es cosa de navigation.cpp, que hace caso
   * a los HC-SR04 y no a la camara. */
  messagesObjectSeen(label, conf, ultraFront());
}

/** Si el movil desaparece, el movimiento manual se corta por seguridad. */
static void handleClientLoss() {
  uint8_t n = webStationCount();
  if (s_lastStations > 0 && n == 0 && navGetMode() == MODE_MANUAL) {
    navManualCommand(DRIVE_STOP);
    LOGW("Se perdio el cliente: motores parados");
  }
  s_lastStations = n;
}

/* ==========================================================================
 * loop() - planificador
 * ==========================================================================*/
void loop() {
  /* --- seguridad y movimiento: lo mas rapido y lo mas prioritario ------ */
  ultraService();       /* dispara los HC-SR04 de uno en uno, nunca a la vez */
  navService();         /* maquina de estados + capa de seguridad           */
  motorsService();      /* rampa de aceleracion                             */
  servosService();      /* joystick proporcional + suavizado del cuello      */

  /* --- sensores lentos: cada uno lleva su propio reloj interno --------- */
  colorService();
  envService();

  /* --- eventos --------------------------------------------------------- */
  handleAiEvents();
  handleWebActions();
  handleClientLoss();

  /* --- interfaz --------------------------------------------------------- */
  faceSetGaze(FACE_GAZE_PAN_SIGN  * servosPanNorm(),
              FACE_GAZE_TILT_SIGN * servosTiltNorm());
  faceService();        /* cara, typewriter y refresco parcial de la OLED   */
  webService();         /* telemetria por WebSocket                          */

  /* --- estado compartido (telemetria/depuracion) ----------------------- */
  uint32_t now = millis();
  if (now - s_lastStateSync >= 200) {
    s_lastStateSync = now;
    syncState();
  }

#if ENABLE_TASK_WDT
  esp_task_wdt_reset();
#endif
}
