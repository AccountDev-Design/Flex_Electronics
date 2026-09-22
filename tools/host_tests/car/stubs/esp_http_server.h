/* esp_http_server.h de mentira. Nombres y firmas copiados a mano del
 * encabezado real de esp-idf v4.4.7
 * (components/esp_http_server/include/esp_http_server.h), que es la base
 * de arduino-esp32 2.0.17. Igual que el resto de stubs: comprueba el uso
 * de la API, no la reemplaza. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <sys/types.h>
#include "freertos/FreeRTOS.h"
#include "esp_camera.h"     /* esp_err_t */

/* El core de arduino-esp32 trae esp_http_server con WebSocket activado.
 * Compilando con -DCAR_TEST_NO_WS se comprueba que el firmware tambien
 * compila (y funciona con el respaldo HTTP) si no lo estuviera. */
#ifndef CAR_TEST_NO_WS
#define CONFIG_HTTPD_WS_SUPPORT 1
#endif
#define HTTPD_RESP_USE_STRLEN ((ssize_t)-1)

typedef void *httpd_handle_t;
typedef int   httpd_method_t;
#define HTTP_GET  1
#define HTTP_POST 3

typedef enum { HTTPD_500_INTERNAL_SERVER_ERROR = 0, HTTPD_400_BAD_REQUEST,
               HTTPD_404_NOT_FOUND } httpd_err_code_t;

typedef struct httpd_req { httpd_handle_t handle; int method; const char *uri;
                           size_t content_len; void *user_ctx; } httpd_req_t;

typedef esp_err_t (*httpd_open_func_t)(httpd_handle_t hd, int sockfd);
typedef void      (*httpd_close_func_t)(httpd_handle_t hd, int sockfd);

typedef struct httpd_config {
  unsigned   task_priority;
  size_t     stack_size;
  BaseType_t core_id;
  uint16_t   server_port;
  uint16_t   ctrl_port;
  uint16_t   max_open_sockets;
  uint16_t   max_uri_handlers;
  uint16_t   max_resp_headers;
  uint16_t   backlog_conn;
  bool       lru_purge_enable;
  uint16_t   recv_wait_timeout;
  uint16_t   send_wait_timeout;
  void      *global_user_ctx;
  void      *global_user_ctx_free_fn;
  void      *global_transport_ctx;
  void      *global_transport_ctx_free_fn;
  bool       enable_so_linger;
  int        linger_timeout;
  httpd_open_func_t  open_fn;
  httpd_close_func_t close_fn;
  void      *uri_match_fn;
} httpd_config_t;

#define HTTPD_DEFAULT_CONFIG() {                 \
    .task_priority = tskIDLE_PRIORITY + 5,       \
    .stack_size = 4096,                          \
    .core_id = tskNO_AFFINITY,                   \
    .server_port = 80,                           \
    .ctrl_port = 32768,                          \
    .max_open_sockets = 7,                       \
    .max_uri_handlers = 8,                       \
    .max_resp_headers = 8,                       \
    .backlog_conn = 5,                           \
    .lru_purge_enable = false,                   \
    .recv_wait_timeout = 5,                      \
    .send_wait_timeout = 5,                      \
    .global_user_ctx = NULL,                     \
    .global_user_ctx_free_fn = NULL,             \
    .global_transport_ctx = NULL,                \
    .global_transport_ctx_free_fn = NULL,        \
    .enable_so_linger = false,                   \
    .linger_timeout = 0,                         \
    .open_fn = NULL,                             \
    .close_fn = NULL,                            \
    .uri_match_fn = NULL                         \
}

typedef struct httpd_uri {
  const char    *uri;
  httpd_method_t method;
  esp_err_t (*handler)(httpd_req_t *r);
  void          *user_ctx;
#ifdef CONFIG_HTTPD_WS_SUPPORT
  bool  is_websocket;
  bool  handle_ws_control_frames;
  const char *supported_subprotocol;
#endif
} httpd_uri_t;

esp_err_t httpd_start(httpd_handle_t *handle, const httpd_config_t *config);
esp_err_t httpd_stop(httpd_handle_t handle);
esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler);
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *field, const char *value);
esp_err_t httpd_resp_send(httpd_req_t *r, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_send_err(httpd_req_t *req, httpd_err_code_t error, const char *msg);
esp_err_t httpd_req_get_url_query_str(httpd_req_t *r, char *buf, size_t buf_len);
esp_err_t httpd_query_key_value(const char *qry, const char *key, char *val, size_t val_size);
int       httpd_req_to_sockfd(httpd_req_t *r);
typedef void (*httpd_work_fn_t)(void *arg);
esp_err_t httpd_queue_work(httpd_handle_t handle, httpd_work_fn_t work, void *arg);

#ifdef CONFIG_HTTPD_WS_SUPPORT
typedef enum { HTTPD_WS_TYPE_CONTINUE = 0x0, HTTPD_WS_TYPE_TEXT = 0x1,
               HTTPD_WS_TYPE_BINARY = 0x2, HTTPD_WS_TYPE_CLOSE = 0x8,
               HTTPD_WS_TYPE_PING = 0x9, HTTPD_WS_TYPE_PONG = 0xA } httpd_ws_type_t;
typedef struct httpd_ws_frame {
  bool final; bool fragmented; httpd_ws_type_t type; uint8_t *payload; size_t len;
} httpd_ws_frame_t;
esp_err_t httpd_ws_recv_frame(httpd_req_t *req, httpd_ws_frame_t *pkt, size_t max_len);
esp_err_t httpd_ws_send_frame(httpd_req_t *req, httpd_ws_frame_t *pkt);
esp_err_t httpd_ws_send_frame_async(httpd_handle_t hd, int fd, httpd_ws_frame_t *frame);
#endif
