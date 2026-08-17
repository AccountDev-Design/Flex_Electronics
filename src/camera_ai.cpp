#include "camera_ai.h"
#include "ai_detector.h"
#include "esp_camera.h"
#include "img_converters.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

static bool             s_camOk      = false;
static ObjectDetector  *s_det        = nullptr;
static SemaphoreHandle_t s_mux       = nullptr;
static TaskHandle_t     s_task       = nullptr;

/* --- resultado compartido con el bucle principal --- */
static char     s_label[20]      = "none";
static float    s_conf           = 0.0f;
static uint32_t s_lastDetMs      = 0;

static bool     s_hasEvent       = false;
static char     s_evtLabel[20]   = "none";
static float    s_evtConf        = 0.0f;

static char     s_lastEvtLabel[20] = "";
static uint32_t s_lastEvtMs      = 0;

static uint32_t s_frames         = 0;
static uint8_t  s_fps10          = 0;

/* ==========================================================================
 * Camara
 * ========================================================================*/
static camera_config_t buildConfig() {
  camera_config_t c;
  memset(&c, 0, sizeof(c));

  c.ledc_channel = (ledc_channel_t)LEDC_CH_CAMERA;
  c.ledc_timer   = (ledc_timer_t)LEDC_TIMER_CAMERA;

  c.pin_d0 = CAM_PIN_D0;   c.pin_d1 = CAM_PIN_D1;
  c.pin_d2 = CAM_PIN_D2;   c.pin_d3 = CAM_PIN_D3;
  c.pin_d4 = CAM_PIN_D4;   c.pin_d5 = CAM_PIN_D5;
  c.pin_d6 = CAM_PIN_D6;   c.pin_d7 = CAM_PIN_D7;
  c.pin_xclk  = CAM_PIN_XCLK;
  c.pin_pclk  = CAM_PIN_PCLK;
  c.pin_vsync = CAM_PIN_VSYNC;
  c.pin_href  = CAM_PIN_HREF;
  c.pin_sccb_sda = CAM_PIN_SIOD;
  c.pin_sccb_scl = CAM_PIN_SIOC;
  c.pin_pwdn  = CAM_PIN_PWDN;
  c.pin_reset = CAM_PIN_RESET;

  c.xclk_freq_hz = CAM_XCLK_HZ;

  /* RGB565 y no JPEG: asi el detector lee los pixeles directamente, sin
   * gastar CPU descomprimiendo. El stream se codifica a JPEG solo cuando
   * alguien lo esta mirando (frame2jpg). */
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size   = CAM_FRAMESIZE;
  c.jpeg_quality = 12;
  c.grab_mode    = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    /* Los frames son grandes (QVGA RGB565 = 150 KB): a la PSRAM.
     * La SRAM interna se deja para las tareas rapidas. */
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.fb_count    = CAM_FB_COUNT;
  } else {
    c.fb_location = CAMERA_FB_IN_DRAM;
    c.fb_count    = 1;
    c.frame_size  = FRAMESIZE_QQVGA;
    LOGW("Sin PSRAM: camara degradada a QQVGA con 1 buffer");
  }
  return c;
}

bool cameraInit() {
  camera_config_t cfg = buildConfig();

  esp_err_t err = esp_camera_init(&cfg);
  if (err != ESP_OK) {
    LOGE("esp_camera_init fallo: 0x%x", err);
    s_camOk = false;
    return false;
  }

  sensor_t *s = esp_camera_sensor_get();
  if (s) {
    /* La camara mira hacia delante montada en el cuello; si tu modulo va
     * del reves, cambia estas dos lineas y nada mas. */
    s->set_vflip(s, 0);
    s->set_hmirror(s, 0);
    s->set_brightness(s, 0);
    s->set_saturation(s, 0);
  }

  s_camOk = true;
  LOGI("Camara lista (%s, PSRAM=%s)",
       (cfg.frame_size == FRAMESIZE_QVGA) ? "QVGA RGB565" : "QQVGA RGB565",
       psramFound() ? "si" : "no");
  return true;
}

bool cameraOk() { return s_camOk; }

/* ==========================================================================
 * Tarea de inferencia
 * ========================================================================*/
static void publish(const Detection &d) {
  uint32_t now = millis();
  xSemaphoreTake(s_mux, portMAX_DELAY);

  strncpy(s_label, d.label, sizeof(s_label) - 1);
  s_label[sizeof(s_label) - 1] = 0;
  s_conf      = d.confidence;
  s_lastDetMs = now;

  /* Cooldown: una misma deteccion no puede generar 50 eventos por segundo.
   * Si cambia la etiqueta si se avisa enseguida, porque eso si es noticia. */
  bool sameLabel = (strcmp(s_lastEvtLabel, d.label) == 0);
  bool cooled    = (now - s_lastEvtMs) >= AI_DETECTION_COOLDOWN_MS;
  if (!sameLabel || cooled) {
    strncpy(s_evtLabel, d.label, sizeof(s_evtLabel) - 1);
    s_evtLabel[sizeof(s_evtLabel) - 1] = 0;
    s_evtConf  = d.confidence;
    s_hasEvent = true;

    strncpy(s_lastEvtLabel, d.label, sizeof(s_lastEvtLabel) - 1);
    s_lastEvtLabel[sizeof(s_lastEvtLabel) - 1] = 0;
    s_lastEvtMs = now;
  }

  xSemaphoreGive(s_mux);
}

static void aiTask(void *arg) {
  (void)arg;
  uint32_t fpsWindowMs = millis();
  uint32_t fpsFrames   = 0;
  uint32_t lastRetryMs = 0;

  for (;;) {
    /* --- si la camara no esta, se reintenta de vez en cuando ----------- */
    if (!s_camOk) {
      uint32_t now = millis();
      if (now - lastRetryMs > 10000) {
        lastRetryMs = now;
        LOGW("Reintentando iniciar la camara...");
        cameraInit();
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    camera_fb_t *fb = esp_camera_fb_get();
    if (fb) {
      Detection d;
      if (s_det && s_det->detect(fb, d) && d.valid) {
        publish(d);
      }
      esp_camera_fb_return(fb);

      s_frames++;
      fpsFrames++;
      uint32_t now = millis();
      if (now - fpsWindowMs >= 1000) {
        s_fps10     = (uint8_t)min<uint32_t>(255, (fpsFrames * 10000UL) /
                                                  (now - fpsWindowMs));
        fpsFrames   = 0;
        fpsWindowMs = now;
      }
    } else {
      /* Un fallo puntual de la camara NO puede parar el robot. */
      vTaskDelay(pdMS_TO_TICKS(100));
    }

    /* Cadencia moderada: no hace falta inferir a 30 fps y asi queda CPU
     * de sobra para el WiFi, el servidor web y la navegacion. */
    vTaskDelay(pdMS_TO_TICKS(AI_PERIOD_MS));
  }
}

void aiStart() {
  if (!s_mux) s_mux = xSemaphoreCreateMutex();

  s_det = createDetector();
  if (s_det && !s_det->begin()) {
    LOGE("El detector no pudo inicializarse");
    s_det = nullptr;
  }
  LOGI("Backend de vision: %s", aiBackendName());

  if (!s_task) {
    xTaskCreatePinnedToCore(aiTask, "ai", AI_TASK_STACK, nullptr,
                            AI_TASK_PRIORITY, &s_task, AI_TASK_CORE);
  }
}

/* ==========================================================================
 * Consulta desde el bucle principal
 * ========================================================================*/
bool aiTakeEvent(char *label, size_t labelLen, float &confidence) {
  if (!s_mux) return false;
  bool got = false;
  xSemaphoreTake(s_mux, portMAX_DELAY);
  if (s_hasEvent) {
    strncpy(label, s_evtLabel, labelLen - 1);
    label[labelLen - 1] = 0;
    confidence = s_evtConf;
    s_hasEvent = false;
    got = true;
  }
  xSemaphoreGive(s_mux);
  return got;
}

void aiCurrent(char *label, size_t labelLen, float &confidence,
               uint32_t &lastDetectionMs) {
  if (!s_mux) {
    strncpy(label, "none", labelLen - 1);
    label[labelLen - 1] = 0;
    confidence = 0; lastDetectionMs = 0;
    return;
  }
  xSemaphoreTake(s_mux, portMAX_DELAY);
  /* Una deteccion vieja ya no vale: caduca sola. */
  if (s_lastDetMs && (millis() - s_lastDetMs) > AI_DETECTION_TTL_MS) {
    strncpy(label, "none", labelLen - 1);
    confidence = 0.0f;
  } else {
    strncpy(label, s_label, labelLen - 1);
    confidence = s_conf;
  }
  label[labelLen - 1] = 0;
  lastDetectionMs = s_lastDetMs;
  xSemaphoreGive(s_mux);
}

const char *aiBackendName() {
  return s_det ? s_det->name() : "no disponible";
}

uint8_t  aiFps10()     { return s_fps10;  }
uint32_t aiFrameCount(){ return s_frames; }

/* ==========================================================================
 * Stream MJPEG
 * ========================================================================*/
bool cameraStreamFrame(uint8_t **jpgOut, size_t *lenOut) {
  if (!s_camOk) return false;
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) return false;

  bool ok;
  if (fb->format == PIXFORMAT_JPEG) {
    /* Copia, porque hay que devolver el buffer a la camara ya. */
    *jpgOut = (uint8_t *)malloc(fb->len);
    ok = (*jpgOut != nullptr);
    if (ok) { memcpy(*jpgOut, fb->buf, fb->len); *lenOut = fb->len; }
  } else {
    ok = frame2jpg(fb, CAM_STREAM_JPEG_QUALITY, jpgOut, lenOut);
  }

  esp_camera_fb_return(fb);
  return ok;
}

void cameraStreamFree(uint8_t *jpg) {
  if (jpg) free(jpg);
}
