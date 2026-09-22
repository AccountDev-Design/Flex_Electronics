/**
 * robot_car_s3.ino - Carrito robotico ESP32-S3 N16R8 (Flex Electronics)
 *
 *   Camara 5 MP  +  L298N (4 motores DC en 2 canales)  +  PCA9685 con 4
 *   servos SG90 de suspension  +  panel web sobre Wi-Fi propio.
 *
 * SIN IMU y SIN modelos de IA: el carrito se conduce a mano desde el panel.
 *
 * REPARTO DE TRABAJO
 * ------------------
 *   nucleo 1 (loop)  rampas de los motores -> suspension -> telemetria
 *   nucleo 0         Wi-Fi, servidor de control (puerto 80) y servidor de
 *                    video (puerto 81), cada uno con su tarea
 *
 * loop() no tiene logica: es un planificador. Cada modulo tiene su
 * service() que avanza un poco y devuelve el control. No hay ni un delay()
 * de espera ni un while() esperando a nadie.
 *
 * ARRANQUE SEGURO
 * ---------------
 * Lo PRIMERO que se ejecuta es motorsPreInit(), que pone los 6 pines del
 * L298N a nivel bajo. Antes del Wi-Fi, antes de la camara y antes de nada:
 * cuanto menos tiempo pasen esos pines flotando, mejor.
 *
 * Aun asi, los pines del ESP32-S3 quedan en alta impedancia durante el
 * reset, asi que las resistencias de 10 kohm a GND del L298N NO son
 * opcionales. Ver docs/ROBOT_CAR_WIRING.md.
 */
#include "car_config.h"
#include "motors.h"
#include "suspension.h"
#include "camera_stream.h"
#include "car_server.h"

static bool s_pwmOk = false;
static bool s_susOk = false;
static bool s_camOk = false;
static bool s_netOk = false;

void setup() {
  /* --- 1. Estado seguro del puente H, cuanto antes -------------------- */
  motorsPreInit();

#if CAR_DEBUG
  Serial.begin(115200);
#endif
  LOGI("%s v%s", CAR_NAME, CAR_FW_VERSION);

  /* --- 2. Traccion ---------------------------------------------------- */
  s_pwmOk = motorsInit();

  /* --- 3. Suspension (I2C + PCA9685) ---------------------------------- */
  s_susOk = suspensionInit();

  /* --- 4. Camara ------------------------------------------------------ */
  s_camOk = cameraInit();

  /* --- 5. Red y panel ------------------------------------------------- */
  s_netOk = carServerBegin();
  if (s_camOk && s_netOk) cameraStartServer();

  /* Resumen unico del arranque. Despues de esto el puerto serie se calla:
   * no hay ni un mensaje periodico. */
  LOGI("Traccion:%s  Suspension:%s  Camara:%s  Red:%s",
       s_pwmOk ? "ok" : "FALLO",
       s_susOk ? "ok" : "FALLO",
       s_camOk ? "ok" : "FALLO",
       s_netOk ? "ok" : "FALLO");

  if (!s_netOk) {
    LOGE("Sin panel web no se puede conducir. Revisa AP_SSID/AP_PASSWORD.");
  } else {
    LOGI("Conecta a la red \"%s\" y abre http://192.168.4.1", AP_SSID);
  }
}

void loop() {
  const uint32_t now = millis();

  /* Rampas y escritura en el L298N a 100 Hz. Es lo primero de la vuelta:
   * la conduccion no espera ni al video ni a la suspension. */
  static uint32_t lastMotorMs = 0;
  if ((uint32_t)(now - lastMotorMs) >= MOTOR_SERVICE_MS) {
    lastMotorMs = now;
    motorsService(now);
  }

  /* Servos: se refrescan cada SUSP_SERVICE_MS (el propio modulo lo mide). */
  suspensionService(now);

  /* Telemetria a los clientes WebSocket, a TELEMETRY_PERIOD_MS. */
  carServerService(now);

  /* 1 ms de cesion de CPU: deja correr a las tareas de red y alimenta al
   * watchdog. No es una espera: las tareas de arriba van por tiempo. */
  delay(1);
}
