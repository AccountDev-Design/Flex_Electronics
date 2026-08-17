#include "web_server.h"
#include "web_page.h"
#include "navigation.h"
#include "motors.h"
#include "servos.h"
#include "ultrasonic.h"
#include "color_sensor.h"
#include "environment_sensor.h"
#include "camera_ai.h"
#include "messages.h"
#include "oled_driver.h"

#include <WiFi.h>
#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static httpd_handle_t s_http   = nullptr;
static httpd_handle_t s_stream = nullptr;

static int      s_wsFds[WS_MAX_CLIENTS];
static uint8_t  s_wsCount = 0;

static char             s_json[900];
static SemaphoreHandle_t s_jsonMux = nullptr;
static uint32_t         s_lastTelemetryMs = 0;

static volatile uint32_t s_actions = 0;

/* ==========================================================================
 * Lista de clientes WebSocket
 * ========================================================================*/
static void wsAdd(int fd) {
  for (uint8_t i = 0; i < s_wsCount; i++) if (s_wsFds[i] == fd) return;
  if (s_wsCount < WS_MAX_CLIENTS) s_wsFds[s_wsCount++] = fd;
}

static void wsRemove(int fd) {
  for (uint8_t i = 0; i < s_wsCount; i++) {
    if (s_wsFds[i] == fd) {
      s_wsFds[i] = s_wsFds[s_wsCount - 1];
      s_wsCount--;
      return;
    }
  }
}

/* ==========================================================================
 * Comandos
 *
 * Protocolo de texto muy corto, para no necesitar un parser JSON dentro
 * del ESP32 (el navegador si recibe JSON, que alli es gratis):
 *
 *   J,<x>,<y>   joystick del cuello, -100..100 en cada eje
 *   M,<F|B|L|R|S>  movimiento del carro
 *   S,<0..100>  velocidad
 *   D,<A|M>     modo autonomo / manual
 *   C           centrar cuello      K  leer color
 *   T           temperatura         H  humedad
 *   X           parada de emergencia R  reanudar
 *   O,<1|2>     controlador OLED (1=SH1106, 2=SSD1306)
 * ========================================================================*/
static void handleCommand(const char *cmd) {
  if (!cmd || !cmd[0]) return;

  switch (cmd[0]) {

    case 'J': {                                   /* joystick del cuello */
      int x = 0, y = 0;
      if (sscanf(cmd + 1, ",%d,%d", &x, &y) == 2) servosSetJoystick(x, y);
      break;
    }

    case 'M': {                                   /* movimiento del carro */
      char c = cmd[2] ? cmd[2] : 'S';
      DriveCmd d = DRIVE_STOP;
      switch (c) {
        case 'F': d = DRIVE_FORWARD;  break;
        case 'B': d = DRIVE_BACKWARD; break;
        case 'L': d = DRIVE_LEFT;     break;
        case 'R': d = DRIVE_RIGHT;    break;
        default:  d = DRIVE_STOP;     break;
      }
      navManualCommand(d);
      break;
    }

    case 'S': {                                   /* velocidad */
      int v = 0;
      if (sscanf(cmd + 1, ",%d", &v) == 1) navSetSpeed((uint8_t)constrain(v, 0, 100));
      break;
    }

    case 'D':                                     /* modo */
      navSetMode(cmd[2] == 'A' ? MODE_AUTONOMOUS : MODE_MANUAL);
      break;

    case 'C':                                     /* centrar cuello */
      servosCenter(true);
      break;

    case 'K':                                     /* leer color */
      colorRequest();
      s_actions |= WACT_SAY_COLOR;
      break;

    case 'T':
      envRequest();
      s_actions |= WACT_SAY_TEMP;
      break;

    case 'H':
      envRequest();
      s_actions |= WACT_SAY_HUM;
      break;

    case 'X':                                     /* DETENER TODO */
      navEmergencyStop();
      break;

    case 'R':
      navResume();
      break;

    case 'O':
      if (cmd[2] == '2') oledSetController(OLED_CTRL_SSD1306);
      else               oledSetController(OLED_CTRL_SH1106);
      break;

    default: break;
  }
}

/* ==========================================================================
 * Telemetria
 * ========================================================================*/
static void buildTelemetry(char *out, size_t len) {
  float df = ultraFront();
  float dr = ultraRear();
  float t  = envTemperatureC();
  float h  = envHumidity();

  char  label[20];
  float conf;
  uint32_t detMs;
  aiCurrent(label, sizeof(label), conf, detMs);

  bool stopped = (navGetState() == ST_STOPPED);

  snprintf(out, len,
    "{\"mode\":\"%s\",\"state\":\"%s\",\"speed\":%u,\"applied\":%u,"
    "\"df\":%.1f,\"dr\":%.1f,\"t\":%.1f,\"h\":%.1f,\"env\":%s,"
    "\"color\":\"%s\",\"colorc\":%.2f,"
    "\"obj\":\"%s\",\"objn\":\"%s\",\"conf\":%.2f,"
    "\"pan\":%d,\"tilt\":%d,\"neckuser\":%s,"
    "\"cam\":%s,\"fps\":%u,\"backend\":\"%s\","
    "\"clients\":%u,\"up\":%lu,\"att\":%u,\"stop\":%s,"
    "\"health\":{\"oled\":%u,\"cam\":%u,\"color\":%u,\"env\":%u,"
    "\"usf\":%u,\"usr\":%u}}",
    modeName(navGetMode()),
    navStateName(navGetState()),
    (unsigned)navGetSpeed(),
    (unsigned)navAppliedSpeed(),
    isnan(df) ? -1.0f : df,
    isnan(dr) ? -1.0f : dr,
    isnan(t)  ?  0.0f : t,
    isnan(h)  ?  0.0f : h,
    envValid() ? "true" : "false",
    colorNameEs(colorLast()),
    colorConfidence(),
    label,
    objectNounEs(label),
    conf,
    servosPanDeg(), servosTiltDeg(),
    servosUserHasControl() ? "true" : "false",
    cameraOk() ? "true" : "false",
    (unsigned)aiFps10(),
    aiBackendName(),
    (unsigned)webStationCount(),
    (unsigned long)(millis() / 1000),
    (unsigned)navEscapeAttempts(),
    stopped ? "true" : "false",
    oledPresent() ? 1u : 0u,
    cameraOk()    ? 1u : 0u,
    colorHealthy()? 1u : 0u,
    envHealthy()  ? 1u : 0u,
    ultraFrontHealthy() ? 1u : 0u,
    ultraRearHealthy()  ? 1u : 0u);
}

/* ==========================================================================
 * Manejadores HTTP
 * ========================================================================*/
static esp_err_t hIndex(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t hTelemetry(httpd_req_t *req) {
  char copy[sizeof(s_json)];
  xSemaphoreTake(s_jsonMux, portMAX_DELAY);
  memcpy(copy, s_json, sizeof(copy));
  xSemaphoreGive(s_jsonMux);

  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, copy, HTTPD_RESP_USE_STRLEN);
}

/**
 * Decodifica %XX y '+'.
 * httpd_query_key_value() NO deshace el escapado, y el navegador manda los
 * comandos con encodeURIComponent (la coma viaja como %2C). Sin esto, la
 * via HTTP de respaldo recibiria "M%2CF" y no entenderia nada.
 */
static void urlDecode(char *s) {
  char *r = s, *w = s;
  while (*r) {
    if (*r == '%' && isxdigit((unsigned char)r[1]) && isxdigit((unsigned char)r[2])) {
      char hex[3] = { r[1], r[2], 0 };
      *w++ = (char)strtol(hex, nullptr, 16);
      r += 3;
    } else if (*r == '+') {
      *w++ = ' ';
      r++;
    } else {
      *w++ = *r++;
    }
  }
  *w = 0;
}

static esp_err_t hCmd(httpd_req_t *req) {
  char query[96];
  char value[64] = {0};
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
    httpd_query_key_value(query, "c", value, sizeof(value));
  }
  urlDecode(value);
  if (value[0]) handleCommand(value);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, "ok", 2);
}

static esp_err_t hWs(httpd_req_t *req) {
  if (req->method == HTTP_GET) {
    /* Apreton de manos terminado: se apunta el socket. */
    wsAdd(httpd_req_to_sockfd(req));
    return ESP_OK;
  }

  httpd_ws_frame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.type = HTTPD_WS_TYPE_TEXT;

  esp_err_t err = httpd_ws_recv_frame(req, &frame, 0);   /* solo longitud */
  if (err != ESP_OK) return err;

  if (frame.len > 0 && frame.len < 64) {
    uint8_t buf[64];
    frame.payload = buf;
    err = httpd_ws_recv_frame(req, &frame, frame.len);
    if (err == ESP_OK) {
      buf[frame.len] = 0;
      handleCommand((const char *)buf);
    }
  }
  return ESP_OK;
}

/** Un cliente se fue: quitarlo de la lista. */
static void onSocketClose(httpd_handle_t hd, int sockfd) {
  (void)hd;
  wsRemove(sockfd);
  close(sockfd);
}

/* ------------------------------------------------------------ MJPEG -----*/
#define STREAM_BOUNDARY "\r\n--frame\r\n"
#define STREAM_PART     "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n"

static esp_err_t hStream(httpd_req_t *req) {
  httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=frame");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");

  char part[64];
  uint8_t fails = 0;
  for (;;) {
    uint8_t *jpg = nullptr;
    size_t   len = 0;

    if (!cameraStreamFrame(&jpg, &len)) {
      /* Un fallo suelto no corta la conexion; una camara que no vuelve, si.
       * Asi el navegador se entera en vez de quedarse esperando siempre. */
      if (++fails > 40) break;                 /* ~10 s sin un solo frame */
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    fails = 0;

    int n = snprintf(part, sizeof(part), STREAM_PART, (unsigned)len);
    esp_err_t e = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (e == ESP_OK) e = httpd_resp_send_chunk(req, part, n);
    if (e == ESP_OK) e = httpd_resp_send_chunk(req, (const char *)jpg, len);
    cameraStreamFree(jpg);
    if (e != ESP_OK) break;

    /* Cadencia moderada: el video no puede comerse la CPU de la
     * navegacion ni el ancho de banda del control. */
    vTaskDelay(pdMS_TO_TICKS(70));
  }
  return ESP_OK;
}

/* ==========================================================================
 * Arranque
 * ========================================================================*/
static bool startServers() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port      = HTTP_PORT;
  cfg.ctrl_port        = 32768;
  cfg.max_open_sockets = 7;
  cfg.lru_purge_enable = true;
  cfg.close_fn         = onSocketClose;
  cfg.stack_size       = 6144;

  if (httpd_start(&s_http, &cfg) != ESP_OK) {
    LOGE("No se pudo arrancar el servidor HTTP");
    return false;
  }

  httpd_uri_t uIndex = { "/",              HTTP_GET, hIndex,     nullptr, false, false, nullptr };
  httpd_uri_t uTel   = { "/api/telemetry", HTTP_GET, hTelemetry, nullptr, false, false, nullptr };
  httpd_uri_t uCmd   = { "/api/cmd",       HTTP_GET, hCmd,       nullptr, false, false, nullptr };
  httpd_uri_t uWs    = { "/ws",            HTTP_GET, hWs,        nullptr, true,  false, nullptr };

  httpd_register_uri_handler(s_http, &uIndex);
  httpd_register_uri_handler(s_http, &uTel);
  httpd_register_uri_handler(s_http, &uCmd);
  httpd_register_uri_handler(s_http, &uWs);

  /* --- servidor aparte para el video --- */
  httpd_config_t scfg = HTTPD_DEFAULT_CONFIG();
  scfg.server_port      = STREAM_PORT;
  scfg.ctrl_port        = 32769;
  scfg.max_open_sockets = 2;
  scfg.lru_purge_enable = true;
  scfg.stack_size       = 5120;

  if (httpd_start(&s_stream, &scfg) == ESP_OK) {
    httpd_uri_t uStream = { "/stream", HTTP_GET, hStream, nullptr, false, false, nullptr };
    httpd_register_uri_handler(s_stream, &uStream);
  } else {
    LOGW("No se pudo arrancar el servidor de video (el panel sigue bien)");
  }
  return true;
}

bool webInit() {
  s_jsonMux = xSemaphoreCreateMutex();
  strcpy(s_json, "{}");

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);

  IPAddress ip(AP_IP_OCTETS), gw(AP_GW_OCTETS), mask(AP_MASK_OCTETS);
  WiFi.softAPConfig(ip, gw, mask);

  if (!WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CLIENTS)) {
    LOGE("No se pudo crear el AP");
    return false;
  }

  LOGI("AP '%s' listo en %s", AP_SSID, WiFi.softAPIP().toString().c_str());
  return startServers();
}

/* ==========================================================================
 * Servicio periodico
 * ========================================================================*/
void webService() {
  uint32_t now = millis();
  if (now - s_lastTelemetryMs < TELEMETRY_PERIOD_MS) return;
  s_lastTelemetryMs = now;

  /* Se construye UNA vez, en el hilo principal, y se guarda protegida.
   * Los manejadores HTTP solo copian: nunca leen los modulos por su
   * cuenta y asi no hay condiciones de carrera. */
  char tmp[sizeof(s_json)];
  buildTelemetry(tmp, sizeof(tmp));

  xSemaphoreTake(s_jsonMux, portMAX_DELAY);
  memcpy(s_json, tmp, sizeof(s_json));
  xSemaphoreGive(s_jsonMux);

  if (!s_wsCount || !s_http) return;

  httpd_ws_frame_t frame;
  memset(&frame, 0, sizeof(frame));
  frame.type    = HTTPD_WS_TYPE_TEXT;
  frame.payload = (uint8_t *)tmp;
  frame.len     = strlen(tmp);

  /* Se recorre al reves para poder borrar sin descolocar el indice. */
  for (int i = (int)s_wsCount - 1; i >= 0; i--) {
    if (httpd_ws_send_frame_async(s_http, s_wsFds[i], &frame) != ESP_OK) {
      wsRemove(s_wsFds[i]);
    }
  }
}

uint8_t webStationCount() { return (uint8_t)WiFi.softAPgetStationNum(); }
uint8_t webWsClients()    { return s_wsCount; }
IPAddress webIP()         { return WiFi.softAPIP(); }

uint32_t webTakeActions() {
  uint32_t a = s_actions;
  s_actions = 0;
  return a;
}
