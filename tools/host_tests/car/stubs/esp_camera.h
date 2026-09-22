/* esp_camera.h de mentira. Los nombres, el orden de los enumerados y las
 * firmas se han copiado a mano de los encabezados reales de
 * espressif/esp32-camera v2.0.4 (driver/include/esp_camera.h y sensor.h),
 * que es la version que empaqueta arduino-esp32 2.0.17.
 *
 * Sirve para comprobar que robot_car_s3/ usa esa API correctamente. NO
 * sustituye a una compilacion real para el ESP32-S3. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "driver/ledc.h"

typedef int esp_err_t;
#define ESP_OK   0
#define ESP_FAIL -1

typedef enum {
  PIXFORMAT_RGB565, PIXFORMAT_YUV422, PIXFORMAT_YUV420, PIXFORMAT_GRAYSCALE,
  PIXFORMAT_JPEG, PIXFORMAT_RGB888, PIXFORMAT_RAW, PIXFORMAT_RGB444,
  PIXFORMAT_RGB555
} pixformat_t;

typedef enum {
  FRAMESIZE_96X96, FRAMESIZE_QQVGA, FRAMESIZE_QCIF, FRAMESIZE_HQVGA,
  FRAMESIZE_240X240, FRAMESIZE_QVGA, FRAMESIZE_CIF, FRAMESIZE_HVGA,
  FRAMESIZE_VGA, FRAMESIZE_SVGA, FRAMESIZE_XGA, FRAMESIZE_HD,
  FRAMESIZE_SXGA, FRAMESIZE_UXGA, FRAMESIZE_FHD, FRAMESIZE_P_HD,
  FRAMESIZE_P_3MP, FRAMESIZE_QXGA, FRAMESIZE_QHD, FRAMESIZE_WQXGA,
  FRAMESIZE_P_FHD, FRAMESIZE_QSXGA, FRAMESIZE_INVALID
} framesize_t;

typedef enum { CAMERA_FB_IN_PSRAM, CAMERA_FB_IN_DRAM } camera_fb_location_t;
typedef enum { CAMERA_GRAB_WHEN_EMPTY, CAMERA_GRAB_LATEST } camera_grab_mode_t;

typedef struct {
  int pin_pwdn, pin_reset, pin_xclk;
  int pin_sccb_sda, pin_sccb_scl;
  int pin_d7, pin_d6, pin_d5, pin_d4, pin_d3, pin_d2, pin_d1, pin_d0;
  int pin_vsync, pin_href, pin_pclk;
  int xclk_freq_hz;
  ledc_timer_t   ledc_timer;
  ledc_channel_t ledc_channel;
  pixformat_t pixel_format;
  framesize_t frame_size;
  int    jpeg_quality;
  size_t fb_count;
  camera_fb_location_t fb_location;
  camera_grab_mode_t   grab_mode;
  int sccb_i2c_port;
} camera_config_t;

typedef struct {
  uint8_t *buf;
  size_t   len;
  size_t   width;
  size_t   height;
  pixformat_t format;
} camera_fb_t;

typedef struct { uint8_t MIDH, MIDL; uint16_t PID; uint8_t VER; } sensor_id_t;

typedef struct { const uint16_t width; const uint16_t height; } resolution_info_t;
extern const resolution_info_t resolution[];

typedef struct {
  const int          model;
  const char        *name;
  const int          sccb_addr;
  const int          pid;
  const framesize_t  max_size;
  const bool         support_jpeg;
} camera_sensor_info_t;

typedef struct _sensor sensor_t;
struct _sensor {
  sensor_id_t id;
  uint8_t     slv_addr;
  pixformat_t pixformat;
  int (*set_pixformat)(sensor_t *s, pixformat_t f);
  int (*set_framesize)(sensor_t *s, framesize_t fs);
  int (*set_quality)  (sensor_t *s, int q);
  int (*set_hmirror)  (sensor_t *s, int enable);
  int (*set_vflip)    (sensor_t *s, int enable);
};

esp_err_t    esp_camera_init(const camera_config_t *config);
esp_err_t    esp_camera_deinit();
camera_fb_t *esp_camera_fb_get();
void         esp_camera_fb_return(camera_fb_t *fb);
sensor_t    *esp_camera_sensor_get();
camera_sensor_info_t *esp_camera_sensor_get_info(sensor_id_t *id);
