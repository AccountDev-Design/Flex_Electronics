#include "camera_stream.h"

#include <string.h>
#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static httpd_handle_t s_server    = nullptr;
static bool           s_ok        = false;
/* Escritas desde la tarea del servidor de video y leidas desde loop():
 * volatile basta porque son escalares sueltos, sin invariantes entre
 * ellos. Ningun dato compuesto cruza de tarea. */
static volatile bool     s_streaming = false;

static char        s_sensorName[16] = "desconocido";
static uint16_t    s_sensorPid      = 0;
static framesize_t s_sensorMax      = FRAMESIZE_SVGA;
static volatile framesize_t s_frameSize = CAM_FRAMESIZE_DEFAULT;
static framesize_t s_maxSelectable  = CAM_FRAMESIZE_INIT;

static volatile uint16_t s_fps10   = 0;
static volatile uint16_t s_errors  = 0;

/* ==========================================================================
 * Inicializacion
 * ========================================================================*/
static camera_config_t buildConfig() {
  camera_config_t c;
  memset(&c, 0, sizeof(c));

  c.ledc_timer   = (ledc_timer_t)LEDC_TIMER_CAMERA;
  c.ledc_channel = (ledc_channel_t)LEDC_CH_CAMERA;

  c.pin_pwdn  = CAM_PIN_PWDN;
  c.pin_reset = CAM_PIN_RESET;
  c.pin_xclk  = CAM_PIN_XCLK;
  c.pin_sccb_sda = CAM_PIN_SIOD;
  c.pin_sccb_scl = CAM_PIN_SIOC;
  c.pin_d7 = CAM_PIN_D7;  c.pin_d6 = CAM_PIN_D6;
  c.pin_d5 = CAM_PIN_D5;  c.pin_d4 = CAM_PIN_D4;
  c.pin_d3 = CAM_PIN_D3;  c.pin_d2 = CAM_PIN_D2;
  c.pin_d1 = CAM_PIN_D1;  c.pin_d0 = CAM_PIN_D0;
  c.pin_vsync = CAM_PIN_VSYNC;
  c.pin_href  = CAM_PIN_HREF;
  c.pin_pclk  = CAM_PIN_PCLK;

  c.xclk_freq_hz = CAM_XCLK_HZ;

  /* JPEG directamente del sensor: el ESP32-S3 no tiene que comprimir nada.
   * Este proyecto no analiza los pixeles (no hay IA), asi que pedir RGB565
   * y convertir despues seria gastar CPU y PSRAM para nada. */
  c.pixel_format = PIXFORMAT_JPEG;
  c.jpeg_quality = CAM_JPEG_QUALITY;

  /* El driver reserva los buffers con ESTE tamano; desde la web solo se
   * podra bajar de aqui. */
  c.frame_size = CAM_FRAMESIZE_INIT;

  /* LATEST descarta los fotogramas atrasados: en un carrito importa mas ver
   * lo que hay AHORA delante que no perder ni un fotograma. */
  c.grab_mode = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.fb_count    = CAM_FB_COUNT;
  } else {
    /* Sin PSRAM no hay sitio para un SVGA: se degrada en vez de fallar. */
    c.fb_location = CAMERA_FB_IN_DRAM;
    c.fb_count    = 1;
    c.frame_size  = FRAMESIZE_QVGA;
  }
  return c;
}

bool cameraInit() {
  camera_config_t cfg = buildConfig();
  s_maxSelectable = cfg.frame_size;

  const esp_err_t err = esp_camera_init(&cfg);
  if (err != ESP_OK) {
    LOGE("esp_camera_init fallo: 0x%04X. Revisa el mapa de pines de la "
         "camara en car_config.h y el cable plano.", (unsigned)err);
    s_ok = false;
    return false;
  }

  sensor_t *s = esp_camera_sensor_get();
  if (!s) {
    LOGE("La camara arranco pero no devuelve sensor");
    esp_camera_deinit();
    s_ok = false;
    return false;
  }

  /* Que sensor hay de verdad. No se supone: se pregunta. */
  s_sensorPid = s->id.PID;
  camera_sensor_info_t *info = esp_camera_sensor_get_info(&s->id);
  if (info && info->name) {
    strncpy(s_sensorName, info->name, sizeof(s_sensorName) - 1);
    s_sensorName[sizeof(s_sensorName) - 1] = '\0';
    s_sensorMax = info->max_size;
    if (!info->support_jpeg) {
      /* Con este driver no deberia llegar aqui (init habria fallado), pero
       * si pasa hay que decirlo en vez de servir basura. */
      LOGE("El sensor %s no admite JPEG: no hay streaming", s_sensorName);
      esp_camera_deinit();
      s_ok = false;
      return false;
    }
  } else {
    snprintf(s_sensorName, sizeof(s_sensorName), "PID 0x%04X", s_sensorPid);
    s_sensorMax = s_maxSelectable;
  }

  /* El tope seleccionable es el menor de: lo que reservo el driver y lo que
   * aguanta el sensor. */
  if (s_sensorMax < s_maxSelectable) s_maxSelectable = s_sensorMax;

  s_ok = true;

  framesize_t want = CAM_FRAMESIZE_DEFAULT;
  if (want > s_maxSelectable) want = s_maxSelectable;
  if (!cameraSetFrameSize(want)) s_frameSize = cfg.frame_size;

  /* Ni vflip ni hmirror: el espejo, el giro y el zoom se hacen con CSS en
   * el navegador. Asi el ESP32-S3 no procesa ni un fotograma de mas. */

  LOGI("Camara lista: %s, %ux%u, JPEG q=%d, PSRAM=%s",
       s_sensorName, cameraWidth(), cameraHeight(), CAM_JPEG_QUALITY,
       psramFound() ? "si" : "no");
  return true;
}

bool        cameraOk()                  { return s_ok; }
const char *cameraSensorName()          { return s_sensorName; }
uint16_t    cameraSensorPid()           { return s_sensorPid; }
framesize_t cameraSensorMaxFrameSize()  { return s_sensorMax; }
framesize_t cameraFrameSize()           { return s_frameSize; }
framesize_t cameraMaxSelectableFrameSize() { return s_maxSelectable; }
bool        cameraStreaming()           { return s_streaming; }
uint16_t    cameraFps10()               { return s_streaming ? s_fps10 : 0; }
uint16_t    cameraErrors()              { return s_errors; }

uint16_t cameraWidth() {
  return s_ok ? resolution[s_frameSize].width : 0;
}
uint16_t cameraHeight() {
  return s_ok ? resolution[s_frameSize].height : 0;
}

bool cameraSetFrameSize(framesize_t fs) {
  if (!s_ok) return false;
  if (fs < FRAMESIZE_QQVGA || fs > s_maxSelectable) return false;

  sensor_t *s = esp_camera_sensor_get();
  if (!s || !s->set_framesize) return false;
  if (s->set_framesize(s, fs) != 0) return false;

  s_frameSize = fs;
  return true;
}

/* ==========================================================================
 * Servidor MJPEG
 * ========================================================================*/
#define STREAM_CONTENT_TYPE "multipart/x-mixed-replace;boundary=frame"
#define STREAM_BOUNDARY     "\r\n--frame\r\n"
#define STREAM_PART_FMT     "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n"

static esp_err_t streamHandler(httpd_req_t *req) {
  if (!s_ok) {
    httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "camara no disponible");
    return ESP_FAIL;
  }
  /* Un solo espectador a la vez. El servidor atiende sus sockets de uno en
   * uno, asi que esto no deberia dispararse nunca; esta por si alguien sube
   * el numero de tareas: dos capturas a la vez desestabilizan el driver. */
  if (s_streaming) {
    httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ya hay un espectador");
    return ESP_FAIL;
  }

  httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "X-Framerate", "variable");

  s_streaming = true;

  char     part[64];
  uint8_t  fails      = 0;
  uint32_t frames     = 0;
  uint32_t windowMs   = millis();
  esp_err_t res       = ESP_OK;

  while (true) {
    camera_fb_t *fb = esp_camera_fb_get();

    if (!fb || fb->format != PIXFORMAT_JPEG || fb->len == 0) {
      if (fb) esp_camera_fb_return(fb);      /* devolver SIEMPRE el buffer */
      s_errors++;
      /* Un fallo suelto no corta la conexion; una camara que no vuelve, si:
       * mejor que el navegador se entere a que se quede esperando. */
      if (++fails > CAM_STREAM_MAX_FAILS) break;
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    fails = 0;

    const int n = snprintf(part, sizeof(part), STREAM_PART_FMT, (unsigned)fb->len);
    res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, part, n);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);

    esp_camera_fb_return(fb);                /* antes de decidir salir */
    if (res != ESP_OK) break;                /* el cliente cerro */

    /* FPS medidos de verdad sobre lo enviado, en ventanas de 1 s. */
    frames++;
    const uint32_t now = millis();
    const uint32_t elapsed = now - windowMs;
    if (elapsed >= 1000) {
      s_fps10  = (uint16_t)((frames * 10000UL) / elapsed);
      frames   = 0;
      windowMs = now;
    }

    /* Cede CPU a la pila de red. Sin esto la tarea del servidor puede
     * monopolizar su nucleo cuando la camara va sobrada. */
#if CAM_STREAM_PACE_MS > 0
    vTaskDelay(pdMS_TO_TICKS(CAM_STREAM_PACE_MS));
#else
    vTaskDelay(1);
#endif
  }

  s_streaming = false;
  s_fps10     = 0;
  /* Chunk vacio = fin de la respuesta. Si el cliente ya se fue da igual. */
  httpd_resp_send_chunk(req, nullptr, 0);
  return ESP_OK;
}

bool cameraStartServer() {
  if (!s_ok) return false;
  if (s_server) return true;

  httpd_config_t cfg   = HTTPD_DEFAULT_CONFIG();
  cfg.server_port      = STREAM_PORT;
  cfg.ctrl_port        = 32769;          /* distinto del servidor de control */
  cfg.max_open_sockets = 2;
  cfg.max_uri_handlers = 2;
  cfg.lru_purge_enable = true;
  cfg.stack_size       = 5120;
  cfg.core_id          = 0;              /* con el Wi-Fi; loop() va en el 1 */

  if (httpd_start(&s_server, &cfg) != ESP_OK) {
    LOGE("No se pudo arrancar el servidor de video");
    s_server = nullptr;
    return false;
  }

  httpd_uri_t uStream = {};
  uStream.uri      = "/stream";
  uStream.method   = HTTP_GET;
  uStream.handler  = streamHandler;
  uStream.user_ctx = nullptr;
  httpd_register_uri_handler(s_server, &uStream);

  LOGI("Video en http://192.168.4.1:%d/stream", STREAM_PORT);
  return true;
}
