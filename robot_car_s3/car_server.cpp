#include "car_server.h"
#include "web_ui.h"
#include "motors.h"
#include "suspension.h"
#include "camera_stream.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>          /* close() del socket en close_fn */
#include <WiFi.h>
#include <esp_http_server.h>

static httpd_handle_t s_http  = nullptr;
static bool           s_apOk  = false;

/* Lista de clientes WebSocket. La toca la tarea del servidor (alta y baja)
 * y la lee loop() para difundir. Spinlock: la seccion son dos lineas. */
static int           s_wsFds[WS_MAX_CLIENTS];
static volatile uint8_t s_wsCount = 0;
static portMUX_TYPE  s_wsMux   = portMUX_INITIALIZER_UNLOCKED;

static uint32_t      s_lastBroadcastMs = 0;
/* Solo lo toca la tarea del servidor (broadcastWork y los manejadores no
 * pueden solaparse: son la misma tarea). */
static char          s_jsonBuf[1024];
static volatile bool s_bcastPending = false;

/* ==========================================================================
 * Lista de clientes WebSocket
 * ========================================================================*/
static void wsAdd(int fd) {
  portENTER_CRITICAL(&s_wsMux);
  bool found = false;
  for (uint8_t i = 0; i < s_wsCount; i++) if (s_wsFds[i] == fd) found = true;
  if (!found && s_wsCount < WS_MAX_CLIENTS) s_wsFds[s_wsCount++] = fd;
  portEXIT_CRITICAL(&s_wsMux);
}

/** @return true si el fd estaba en la lista (era un cliente de control). */
static bool wsRemove(int fd) {
  bool was = false;
  portENTER_CRITICAL(&s_wsMux);
  for (uint8_t i = 0; i < s_wsCount; i++) {
    if (s_wsFds[i] == fd) {
      s_wsFds[i] = s_wsFds[s_wsCount - 1];
      s_wsCount--;
      was = true;
      break;
    }
  }
  portEXIT_CRITICAL(&s_wsMux);
  return was;
}

uint8_t carServerWsClients() { return s_wsCount; }
bool    carServerApOk()      { return s_apOk; }
bool    carServerHttpOk()    { return s_http != nullptr; }

/* ==========================================================================
 * Protocolo de comandos
 * ----------------------------------------------------------------------------
 * Texto corto en vez de JSON: el navegador puede permitirse el JSON, el
 * ESP32-S3 no tiene por que gastar CPU ni RAM analizandolo 5 veces por
 * segundo. La telemetria si va en JSON, que es de bajada y va a 4 Hz.
 *
 *   M,<F|B|L|R|S>   movimiento (adelante/atras/izq/der/parar)
 *   P               latido: renueva el failsafe sin cambiar la orden
 *   V,<0..255>      tope de velocidad
 *   B,<F|I>         frenado: Friccion simulada / Inercia
 *   F,<duty/s>      rampa del modo friccion
 *   X               parada de emergencia      R  reanudar
 *   A,<del>,<tra>   suspension por ejes, 0..100 (-1 = no cambiar)
 *   G,<0..100>      altura global
 *   W,<0..3>,<pct>  una rueda concreta
 *   Z               suspension a la posicion de reposo
 *   C,<framesize>   resolucion de la camara (indice de framesize_t)
 * ========================================================================*/
static void handleCommand(const char *cmd) {
  if (!cmd || !cmd[0]) return;
  const uint32_t now = millis();

  switch (cmd[0]) {

    case 'M': {
      DriveCmd d = DRIVE_STOP;
      switch (cmd[1] == ',' ? cmd[2] : '\0') {
        case 'F': d = DRIVE_FORWARD;  break;
        case 'B': d = DRIVE_BACKWARD; break;
        case 'L': d = DRIVE_LEFT;     break;
        case 'R': d = DRIVE_RIGHT;    break;
        default:  d = DRIVE_STOP;     break;
      }
      motorsCommand(d, now);
      break;
    }

    case 'P':
      motorsHeartbeat(now);
      break;

    case 'V': {
      int v = 0;
      if (sscanf(cmd + 1, ",%d", &v) == 1) {
        if (v < 0) v = 0;
        if (v > MOTOR_PWM_MAX) v = MOTOR_PWM_MAX;
        motorsSetSpeedLimit((uint16_t)v);
      }
      break;
    }

    case 'B':
      motorsSetBrakeMode((cmd[1] == ',' && cmd[2] == 'I') ? BRAKE_COAST
                                                          : BRAKE_FRICTION);
      break;

    case 'F': {
      int r = 0;
      if (sscanf(cmd + 1, ",%d", &r) == 1) {
        if (r < DRIVE_FRICTION_MIN_RATE) r = DRIVE_FRICTION_MIN_RATE;
        if (r > DRIVE_FRICTION_MAX_RATE) r = DRIVE_FRICTION_MAX_RATE;
        motorsSetFrictionRate((uint16_t)r);
      }
      break;
    }

    case 'X':
      motorsEmergencyStop(now);
      break;

    case 'R':
      motorsResume(now);
      break;

    case 'A': {
      int f = -1, r = -1;
      if (sscanf(cmd + 1, ",%d,%d", &f, &r) == 2) {
        if (f >= 0) suspensionSetFront((float)f);
        if (r >= 0) suspensionSetRear((float)r);
      }
      break;
    }

    case 'G': {
      int h = -1;
      if (sscanf(cmd + 1, ",%d", &h) == 1 && h >= 0) suspensionSetHeight((float)h);
      break;
    }

    case 'W': {
      int idx = -1, pct = -1;
      if (sscanf(cmd + 1, ",%d,%d", &idx, &pct) == 2 &&
          idx >= 0 && idx < SUSP_SERVO_COUNT && pct >= 0) {
        suspensionSetWheel((uint8_t)idx, (float)pct);
      }
      break;
    }

    case 'Z':
      suspensionReset();
      break;

    case 'C': {
      int fs = -1;
      if (sscanf(cmd + 1, ",%d", &fs) == 1 && fs >= 0) {
        cameraSetFrameSize((framesize_t)fs);
      }
      break;
    }

    default:
      break;
  }
}

/* ==========================================================================
 * Telemetria
 * ========================================================================*/
static char cmdLetter(DriveCmd c) {
  switch (c) {
    case DRIVE_FORWARD:  return 'F';
    case DRIVE_BACKWARD: return 'B';
    case DRIVE_LEFT:     return 'L';
    case DRIVE_RIGHT:    return 'R';
    default:             return 'S';
  }
}

static const char *stopText(StopCause s) {
  switch (s) {
    case STOP_NONE:      return "ok";
    case STOP_RELEASED:  return "parado";
    case STOP_COMM_LOST: return "sin_enlace";
    case STOP_EMERGENCY: return "emergencia";
    default:             return "?";
  }
}

static int buildStateJson(char *out, size_t cap, uint32_t nowMs) {
  const DriveSnapshot d = motorsSnapshot(nowMs);

  return snprintf(out, cap,
    "{\"fw\":\"%s\",\"up\":%lu,"
    "\"drv\":{\"cmd\":\"%c\",\"l\":%d,\"r\":%d,\"lim\":%u,\"mode\":\"%c\","
             "\"fric\":%u,\"stop\":\"%s\",\"estop\":%s,\"age\":%lu,\"pwm\":%s},"
    "\"sus\":{\"ok\":%s,\"err\":%u,\"t\":[%d,%d,%d,%d],\"c\":[%d,%d,%d,%d],"
             "\"us\":[%u,%u,%u,%u]},"
    "\"cam\":{\"ok\":%s,\"sen\":\"%s\",\"w\":%u,\"h\":%u,\"fs\":%d,\"fsmax\":%d,"
             "\"live\":%s,\"fps10\":%u,\"err\":%u},"
    "\"net\":{\"ap\":%s,\"sta\":%u,\"ws\":%u},"
    "\"sys\":{\"heap\":%lu,\"psram\":%lu}}",
    CAR_FW_VERSION, (unsigned long)(nowMs / 1000UL),
    cmdLetter(d.cmd), (int)d.left, (int)d.right, (unsigned)d.speedLimit,
      (d.mode == BRAKE_COAST) ? 'I' : 'F', (unsigned)d.frictionRate,
      stopText(d.stop), d.emergency ? "true" : "false",
      (unsigned long)d.commandAgeMs, motorsReady() ? "true" : "false",
    suspensionOk() ? "true" : "false", (unsigned)suspensionErrors(),
      (int)(suspensionTargetPct(0) + 0.5f), (int)(suspensionTargetPct(1) + 0.5f),
      (int)(suspensionTargetPct(2) + 0.5f), (int)(suspensionTargetPct(3) + 0.5f),
      (int)(suspensionCurrentPct(0) + 0.5f), (int)(suspensionCurrentPct(1) + 0.5f),
      (int)(suspensionCurrentPct(2) + 0.5f), (int)(suspensionCurrentPct(3) + 0.5f),
      (unsigned)suspensionPulseUs(0), (unsigned)suspensionPulseUs(1),
      (unsigned)suspensionPulseUs(2), (unsigned)suspensionPulseUs(3),
    cameraOk() ? "true" : "false", cameraSensorName(),
      (unsigned)cameraWidth(), (unsigned)cameraHeight(),
      (int)cameraFrameSize(), (int)cameraMaxSelectableFrameSize(),
      cameraStreaming() ? "true" : "false", (unsigned)cameraFps10(),
      (unsigned)cameraErrors(),
    s_apOk ? "true" : "false", (unsigned)WiFi.softAPgetStationNum(),
      (unsigned)s_wsCount,
    (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getFreePsram());
}

/* ==========================================================================
 * Manejadores HTTP
 * ========================================================================*/
static esp_err_t hIndex(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, CAR_WEB_UI, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t sendState(httpd_req_t *req) {
  char buf[1024];
  const int n = buildStateJson(buf, sizeof(buf), millis());
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  if (n <= 0) return httpd_resp_send(req, "{}", 2);
  return httpd_resp_send(req, buf, (size_t)n < sizeof(buf) ? n : (int)sizeof(buf) - 1);
}

static esp_err_t hState(httpd_req_t *req) {
  return sendState(req);
}

/** Respaldo sin WebSocket: GET /api/cmd?c=M,F */
static esp_err_t hCmd(httpd_req_t *req) {
  char query[64];
  char value[40];
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
      httpd_query_key_value(query, "c", value, sizeof(value)) == ESP_OK) {
    handleCommand(value);
  }
  /* Se responde con el estado: asi el respaldo HTTP recibe telemetria en
   * la misma peticion y no necesita sondear aparte. */
  return sendState(req);
}

#ifdef CONFIG_HTTPD_WS_SUPPORT
static esp_err_t hWs(httpd_req_t *req) {
  if (req->method == HTTP_GET) {          /* apreton de manos */
    wsAdd(httpd_req_to_sockfd(req));
    return ESP_OK;
  }

  httpd_ws_frame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.type = HTTPD_WS_TYPE_TEXT;

  /* Primera llamada con max_len = 0: solo rellena la longitud. */
  if (httpd_ws_recv_frame(req, &frame, 0) != ESP_OK) return ESP_FAIL;

  if (frame.len > 0 && frame.len < 48) {
    uint8_t buf[48];
    frame.payload = buf;
    if (httpd_ws_recv_frame(req, &frame, frame.len) == ESP_OK) {
      buf[frame.len] = 0;
      if (frame.type == HTTPD_WS_TYPE_TEXT) handleCommand((const char *)buf);
    }
  }
  return ESP_OK;
}
#endif /* CONFIG_HTTPD_WS_SUPPORT */

/** Un socket se cierra. Si era un cliente de control, el carrito para. */
static void onSocketClose(httpd_handle_t hd, int sockfd) {
  (void)hd;
  const bool wasControl = wsRemove(sockfd);
  if (wasControl && s_wsCount == 0) {
    /* No se espera al timeout: si quien conducia ha cerrado, se para ya. */
    motorsCommand(DRIVE_STOP, millis());
  }
  close(sockfd);
}

/* ==========================================================================
 * Arranque
 * ========================================================================*/
static bool startAp() {
  WiFi.mode(WIFI_AP);

  const IPAddress ip(AP_IP_OCTETS);
  const IPAddress gw(AP_GW_OCTETS);
  const IPAddress mask(AP_MASK_OCTETS);
  if (!WiFi.softAPConfig(ip, gw, mask)) {
    LOGW("softAPConfig fallo; se usara la IP por defecto");
  }

  /* Una clave de menos de 8 caracteres deja el AP ABIERTO sin avisar. */
  const char *pass = AP_PASSWORD;
  if (strlen(pass) < 8) {
    LOGW("AP_PASSWORD tiene menos de 8 caracteres: la red quedaria abierta");
    return false;
  }

  if (!WiFi.softAP(AP_SSID, pass, AP_CHANNEL, 0, AP_MAX_CLIENTS)) {
    LOGE("No se pudo crear el Access Point");
    return false;
  }
  return true;
}

bool carServerBegin() {
  s_apOk = startAp();
  if (!s_apOk) return false;

  httpd_config_t cfg   = HTTPD_DEFAULT_CONFIG();
  cfg.server_port      = HTTP_PORT;
  cfg.ctrl_port        = 32768;
  cfg.max_open_sockets = 5;
  cfg.max_uri_handlers = 5;
  cfg.lru_purge_enable = true;
  cfg.close_fn         = onSocketClose;
  cfg.stack_size       = 8192;           /* buildStateJson usa ~1 KB de pila */
  /* Un cliente muerto no puede tener secuestrada la tarea del servidor
   * cinco segundos. Con 2 s se recupera antes; y mientras tanto no llegan
   * ordenes, asi que el failsafe para el carrito, que es el fallo seguro. */
  cfg.send_wait_timeout = 2;
  cfg.core_id          = 0;              /* junto al Wi-Fi; loop() va en el 1 */

  if (httpd_start(&s_http, &cfg) != ESP_OK) {
    LOGE("No se pudo arrancar el servidor de control");
    s_http = nullptr;
    return false;
  }

  httpd_uri_t u = {};
  u.uri = "/";            u.method = HTTP_GET; u.handler = hIndex;
  httpd_register_uri_handler(s_http, &u);
  u = httpd_uri_t();
  u.uri = "/api/state";   u.method = HTTP_GET; u.handler = hState;
  httpd_register_uri_handler(s_http, &u);
  u = httpd_uri_t();
  u.uri = "/api/cmd";     u.method = HTTP_GET; u.handler = hCmd;
  httpd_register_uri_handler(s_http, &u);

#ifdef CONFIG_HTTPD_WS_SUPPORT
  u = httpd_uri_t();
  u.uri = "/ws";          u.method = HTTP_GET; u.handler = hWs;
  u.is_websocket = true;
  httpd_register_uri_handler(s_http, &u);
#else
  #warning "esp_http_server sin WebSocket: el panel usara el respaldo HTTP"
#endif

  LOGI("Panel en http://%s  (SSID %s)",
       WiFi.softAPIP().toString().c_str(), AP_SSID);
  return true;
}

/* ==========================================================================
 * Difusion de telemetria
 * ----------------------------------------------------------------------------
 * El envio NO se hace desde loop(). httpd_ws_send_frame_async escribe en el
 * socket y puede quedarse bloqueado hasta send_wait_timeout si el cliente
 * no lee (movil que se aleja, Wi-Fi saturado). Si eso ocurriera dentro de
 * loop(), las rampas y el failsafe de los motores dejarian de ejecutarse:
 * justo lo contrario de lo que tiene que pasar cuando se pierde el enlace.
 *
 * Por eso loop() solo ENCOLA el trabajo con httpd_queue_work() y quien
 * envia es la tarea del servidor. Si esa tarea se bloquea, lo unico que
 * pasa es que dejan de llegar ordenes... y entonces el failsafe para el
 * carrito. Fallo seguro.
 * ========================================================================*/
#ifdef CONFIG_HTTPD_WS_SUPPORT
static void broadcastWork(void *arg) {
  (void)arg;
  s_bcastPending = false;
  if (s_wsCount == 0) return;

  const int n = buildStateJson(s_jsonBuf, sizeof(s_jsonBuf), millis());
  if (n <= 0) return;
  /* snprintf devuelve lo que HABRIA escrito: si no cupo, hay que quedarse
   * con lo que realmente hay en el buffer. */
  size_t len = (size_t)n;
  if (len >= sizeof(s_jsonBuf)) len = sizeof(s_jsonBuf) - 1;

  httpd_ws_frame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.type    = HTTPD_WS_TYPE_TEXT;
  frame.payload = (uint8_t *)s_jsonBuf;
  frame.len     = len;

  int     fds[WS_MAX_CLIENTS];
  uint8_t count;
  portENTER_CRITICAL(&s_wsMux);
  count = s_wsCount;
  for (uint8_t i = 0; i < count; i++) fds[i] = s_wsFds[i];
  portEXIT_CRITICAL(&s_wsMux);

  for (uint8_t i = 0; i < count; i++) {
    if (httpd_ws_send_frame_async(s_http, fds[i], &frame) != ESP_OK) {
      /* Cliente muerto: fuera de la lista. El close_fn hara el resto. */
      wsRemove(fds[i]);
    }
  }
}
#endif

void carServerService(uint32_t nowMs) {
  if (!s_http) return;
  if ((uint32_t)(nowMs - s_lastBroadcastMs) < TELEMETRY_PERIOD_MS) return;
  s_lastBroadcastMs = nowMs;

#ifdef CONFIG_HTTPD_WS_SUPPORT
  if (s_wsCount == 0) return;
  /* Si el envio anterior sigue sin despacharse, no se encolan mas: la
   * telemetria es prescindible, el bucle de control no. */
  if (s_bcastPending) return;

  s_bcastPending = true;
  if (httpd_queue_work(s_http, broadcastWork, nullptr) != ESP_OK) {
    s_bcastPending = false;
  }
#endif
}
