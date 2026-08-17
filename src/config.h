/**
 * config.h - Configuracion central del Robot IA ESP32-S3 N16R8
 *
 * TODO parametro ajustable del robot vive aqui. Ningun otro modulo
 * debe declarar constantes de hardware.
 *
 * Cualquier valor puede sobreescribirse desde platformio.ini con
 * build_flags = -DNOMBRE=valor  (todos usan #ifndef).
 */
#pragma once

#include <Arduino.h>

/* ============================================================================
 * 0. IDENTIDAD
 * ==========================================================================*/
#define ROBOT_NAME          "ROBOT IA"
#define FIRMWARE_VERSION    "1.0.0"

/* ============================================================================
 * 1. WIFI SOFTAP  (el robot crea su propia red, NO necesita router)
 * ==========================================================================*/
#ifndef AP_SSID
#define AP_SSID             "Robot_IA_S3"
#endif
#ifndef AP_PASSWORD
#define AP_PASSWORD         "RobotIA2026"      /* minimo 8 caracteres */
#endif
#ifndef AP_CHANNEL
#define AP_CHANNEL          6
#endif
#ifndef AP_MAX_CLIENTS
#define AP_MAX_CLIENTS      4
#endif
/* IP fija del AP: 192.168.4.1 (valor por defecto del ESP32) */
#define AP_IP_OCTETS        192, 168, 4, 1
#define AP_GW_OCTETS        192, 168, 4, 1
#define AP_MASK_OCTETS      255, 255, 255, 0

#define HTTP_PORT           80
#define STREAM_PORT         81      /* servidor separado: el video nunca
                                       bloquea el panel de control        */

/* ============================================================================
 * 2. MAPA DE GPIO
 * ----------------------------------------------------------------------------
 * PINES INTOCABLES DEL MODULO ESP32-S3-WROOM-1 N16R8:
 *   GPIO26..32  -> SPI flash interno (16 MB)
 *   GPIO33..37  -> PSRAM OPI interna (8 MB)   <-- N16R8 = octal PSRAM
 *   GPIO19,20   -> USB D-/D+ nativo
 * Estos NUNCA se usan para nada mas.
 * ==========================================================================*/

/* ---- 2.1 Camara 2 MP (OV2640) -------------------------------------------
 * Perfil por defecto: placa "Freenove ESP32-S3-WROOM CAM", que es la
 * combinacion habitual ESP32-S3 N16R8 + camara 2MP + microSD.
 * Si tu placa es otra, cambia el perfil con -DCAMERA_MODEL_XXX.
 * NO modificar estos pines si la camara ya funciona.                      */
#if !defined(CAMERA_MODEL_FREENOVE_S3) && !defined(CAMERA_MODEL_XIAO_S3) && \
    !defined(CAMERA_MODEL_ESP32S3_EYE)
#define CAMERA_MODEL_FREENOVE_S3
#endif

#if defined(CAMERA_MODEL_FREENOVE_S3)
  #define CAM_PIN_PWDN    -1
  #define CAM_PIN_RESET   -1
  #define CAM_PIN_XCLK    15
  #define CAM_PIN_SIOD     4
  #define CAM_PIN_SIOC     5
  #define CAM_PIN_D7      16
  #define CAM_PIN_D6      17
  #define CAM_PIN_D5      18
  #define CAM_PIN_D4      12
  #define CAM_PIN_D3      10
  #define CAM_PIN_D2       8
  #define CAM_PIN_D1       9
  #define CAM_PIN_D0      11
  #define CAM_PIN_VSYNC    6
  #define CAM_PIN_HREF     7
  #define CAM_PIN_PCLK    13
#elif defined(CAMERA_MODEL_XIAO_S3)
  #define CAM_PIN_PWDN    -1
  #define CAM_PIN_RESET   -1
  #define CAM_PIN_XCLK    10
  #define CAM_PIN_SIOD    40
  #define CAM_PIN_SIOC    39
  #define CAM_PIN_D7      48
  #define CAM_PIN_D6      11
  #define CAM_PIN_D5      12
  #define CAM_PIN_D4      14
  #define CAM_PIN_D3      16
  #define CAM_PIN_D2      18
  #define CAM_PIN_D1      17
  #define CAM_PIN_D0      15
  #define CAM_PIN_VSYNC   38
  #define CAM_PIN_HREF    47
  #define CAM_PIN_PCLK    13
#else /* ESP32-S3-EYE */
  #define CAM_PIN_PWDN    -1
  #define CAM_PIN_RESET   -1
  #define CAM_PIN_XCLK    15
  #define CAM_PIN_SIOD     4
  #define CAM_PIN_SIOC     5
  #define CAM_PIN_D7      16
  #define CAM_PIN_D6      17
  #define CAM_PIN_D5      18
  #define CAM_PIN_D4      12
  #define CAM_PIN_D3      10
  #define CAM_PIN_D2       8
  #define CAM_PIN_D1       9
  #define CAM_PIN_D0      11
  #define CAM_PIN_VSYNC    6
  #define CAM_PIN_HREF     7
  #define CAM_PIN_PCLK    13
#endif

/* ---- 2.2 microSD (SDMMC 1-bit de la placa Freenove) ----------------------
 * DESACTIVADA por defecto: el ESP32-S3 ya no tiene GPIO libres suficientes
 * para camara + todos los sensores + L298N. Ver docs/WIRING.md.
 * Si la activas, debes mover el L298N (ver 2.9).                          */
#ifndef ENABLE_SDCARD
#define ENABLE_SDCARD       0
#endif
#define SD_PIN_CLK          39
#define SD_PIN_CMD          38
#define SD_PIN_D0           40

/* ---- 2.3 Bus I2C compartido: OLED 1.3" + TCS34725 -----------------------
 * Fijado por el usuario. NO MODIFICAR.                                     */
#define I2C_SDA_PIN         21
#define I2C_SCL_PIN         14
#define I2C_FREQ_HZ         400000UL   /* 400 kHz = maximo del TCS34725 */

/* ---- 2.4 TCS34725 (sensor de color RGB) ---------------------------------*/
#define TCS_LED_PIN         47         /* LED del modulo, activo en ALTO */
#define TCS_I2C_ADDR        0x29

/* ---- 2.5 OLED 1.3" I2C ---------------------------------------------------
 * La direccion se AUTODETECTA en tiempo de ejecucion (0x3C o 0x3D).
 * El controlador de una 1.3" suele ser SH1106; una 0.96" suele ser SSD1306.
 * OLED_CONTROLLER: 0 = autodeteccion por sondeo, 1 = SH1106, 2 = SSD1306.  */
#ifndef OLED_CONTROLLER
#define OLED_CONTROLLER     0
#endif
#define OLED_WIDTH          128
#define OLED_HEIGHT         64

/* ---- 2.6 DHT11 -----------------------------------------------------------*/
#define DHT11_PIN           2

/* ---- 2.7 Servos del cuello Pan/Tilt (SG90) ------------------------------*/
#define SERVO_PAN_PIN       1
#define SERVO_TILT_PIN      42

/* ---- 2.8 HC-SR04 (ECHO con divisor de tension en el hardware) -----------*/
#define US_FRONT_TRIG_PIN   41
#define US_FRONT_ECHO_PIN   43     /* = U0TXD. Libre porque Serial va por USB-CDC */
#define US_REAR_TRIG_PIN    44     /* = U0RXD. Idem.                              */
#define US_REAR_ECHO_PIN    48

/* ---- 2.9 L298N -----------------------------------------------------------
 * No habia configuracion previa en el proyecto (repositorio vacio), asi que
 * se define aqui con los UNICOS GPIO que quedan libres.
 *
 * MODO POR DEFECTO: 4 hilos (PWM directo sobre IN1..IN4).
 *   -> Deja los jumpers ENA y ENB del L298N PUESTOS (a 5V).
 *   -> Da control independiente de sentido y velocidad por lado.
 *   -> Ahorra 2 GPIO que el ESP32-S3 sencillamente no tiene.
 *
 * Canal A = motores IZQUIERDOS (los dos en paralelo)
 * Canal B = motores DERECHOS  (los dos en paralelo)
 *
 * IMPORTANTE (hardware): pon una resistencia de 10 kohm a GND en cada una
 * de las 4 entradas del L298N. Durante el reset los GPIO quedan en alta
 * impedancia y sin pull-down el motor podria arrancar solo.               */
#ifndef L298N_USE_ENABLE_PINS
#define L298N_USE_ENABLE_PINS   0
#endif

#if ENABLE_SDCARD
  /* Con microSD activa solo quedan pines de strapping -> configuracion
     no recomendada, se deja documentada pero hay que revisarla a mano. */
  #define MOT_LEFT_IN1     3
  #define MOT_LEFT_IN2    45
  #define MOT_RIGHT_IN3   46
  #define MOT_RIGHT_IN4    0
  #warning "ENABLE_SDCARD=1 obliga a usar pines de strapping para el L298N. Revisa docs/WIRING.md"
#else
  #define MOT_LEFT_IN1    38
  #define MOT_LEFT_IN2    39
  #define MOT_RIGHT_IN3   40
  #define MOT_RIGHT_IN4    3
#endif

#if L298N_USE_ENABLE_PINS
  #define MOT_LEFT_ENA    45
  #define MOT_RIGHT_ENB   46
#endif

/* Invierte el sentido de un lado si el carro gira al reves al cablearlo */
#ifndef MOT_LEFT_INVERT
#define MOT_LEFT_INVERT     0
#endif
#ifndef MOT_RIGHT_INVERT
#define MOT_RIGHT_INVERT    0
#endif

/* ============================================================================
 * 3. PWM (LEDC)
 * ==========================================================================*/
#define MOTOR_PWM_FREQ_HZ   20000      /* 20 kHz: fuera del rango audible */
#define MOTOR_PWM_BITS      10         /* 0..1023                          */
#define MOTOR_PWM_MAX       ((1 << MOTOR_PWM_BITS) - 1)

#define SERVO_PWM_FREQ_HZ   50
#define SERVO_PWM_BITS      16
#define SERVO_PWM_MAX       ((1UL << SERVO_PWM_BITS) - 1)

/* Canales LEDC (solo los usa el core 2.x; el 3.x los asigna solo).
 * El ESP32-S3 tiene 8 canales y 4 temporizadores (canales n y n+1 comparten
 * temporizador). Reparto pensado para que la camara SIEMPRE tenga el suyo:
 *
 *   modo 4 hilos (por defecto): ch0-3 motores | ch4-5 servos | ch7 camara
 *   modo ENA/ENB:               ch0-1 enables | ch4-5 servos | ch7 camara
 */
#define LEDC_CH_MOT_L1      0
#define LEDC_CH_MOT_L2      1
#define LEDC_CH_MOT_R3      2
#define LEDC_CH_MOT_R4      3
#define LEDC_CH_SERVO_PAN   4
#define LEDC_CH_SERVO_TILT  5
#define LEDC_CH_MOT_ENA     0      /* solo en modo ENA/ENB */
#define LEDC_CH_MOT_ENB     1
#define LEDC_CH_CAMERA      7      /* XCLK de la camara */
#define LEDC_TIMER_CAMERA   3

/* ============================================================================
 * 4. MOTORES
 * ==========================================================================*/
#define MOTOR_MIN_DUTY_PCT      28   /* por debajo de esto el motor no gira */
#define MOTOR_DEFAULT_SPEED_PCT 60
#define MOTOR_RAMP_PCT_PER_S    280  /* arranque suave: evita picos de corriente */
#define MOTOR_TURN_SPEED_PCT    62   /* velocidad al rotar sobre su eje     */
#define MOTOR_REVERSE_SPEED_PCT 55

/* Velocidad maxima permitida en modo autonomo (independiente del slider) */
#define AUTO_MAX_SPEED_PCT      70

/* Calibracion de giro: milisegundos de rotacion por grado, a
 * MOTOR_TURN_SPEED_PCT. Ajustalo midiendo un giro real de 90 grados.      */
#ifndef TURN_MS_PER_DEG
#define TURN_MS_PER_DEG         7.5f
#endif

/* ============================================================================
 * 5. FAILSAFE DEL CONTROL MANUAL
 * ==========================================================================*/
/* Si el navegador deja de renovar el comando de movimiento, paramos. */
#define MANUAL_CMD_TIMEOUT_MS   700
/* El navegador reenvia el comando activo cada 250 ms. */
#define MANUAL_HEARTBEAT_MS     250

/* ============================================================================
 * 6. ULTRASONIDOS
 * ==========================================================================*/
#define US_MIN_VALID_CM         2.0f
#define US_MAX_VALID_CM         400.0f
#define US_TIMEOUT_US           25000UL   /* ~4.3 m ida y vuelta */
/* Separacion entre disparos: garantiza que NUNCA suenan los dos a la vez
 * y que el eco del anterior se ha extinguido por completo.               */
#define US_INTER_PING_MS        35
#define US_CYCLE_GAP_MS         15
/* Filtro: mediana de 3 + suavizado exponencial ligero */
#define US_EMA_ALPHA            0.55f
/* Tras cuantos ms sin lectura valida se considera el sensor perdido */
#define US_STALE_MS             1200

/* ============================================================================
 * 7. NAVEGACION AUTONOMA
 * ==========================================================================*/
#define NAV_OBSTACLE_STOP_CM    28.0f   /* freno total                     */
#define NAV_OBSTACLE_SLOW_CM    55.0f   /* empieza a reducir velocidad     */
#define NAV_CRITICAL_CM         15.0f   /* prohibido avanzar, sin excusas  */
#define NAV_REAR_CLEAR_CM       35.0f   /* espacio minimo para retroceder  */
#define NAV_REAR_CRITICAL_CM    18.0f
#define NAV_PATH_CLEAR_CM       60.0f   /* se considera "salida encontrada"*/

#define NAV_REVERSE_MS          900     /* duracion del retroceso de escape*/
#define NAV_SETTLE_MS           260     /* espera tras parar antes de medir*/
#define NAV_SCAN_SETTLE_MS      420     /* espera a que el servo se asiente*/
#define NAV_SCAN_SAMPLES        3
#define NAV_SCAN_ANGLE_DEG      55      /* +-55 grados de barrido del cuello*/
#define NAV_SCAN_SIMILAR_CM     18.0f   /* dos lados "parecidos" -> azar   */

/* El HC-SR04 delantero va montado sobre el servo PAN: al girar la cabeza
 * mide en esa direccion, que es justo lo que permite comparar izquierda y
 * derecha. Ponlo a 0 si lo llevas fijo al chasis. */
#ifndef FRONT_SENSOR_ON_NECK
#define FRONT_SENSOR_ON_NECK    1
#endif
/* Amplitud del vaiven de cabeza MIENTRAS CIRCULA (grados).
 *
 * Con el HC-SR04 montado sobre el servo PAN, girar la cabeza mientras se
 * avanza equivale a dejar de vigilar el frente. Medido en simulacion
 * (60 arranques desde un rincon, 120 s cada uno):
 *
 *      0 grados ->    0 choques        18 grados ->  173 choques
 *      8 grados ->    0 choques        30 grados -> 1627 choques
 *
 * 8 grados da vidilla al robot sin perder de vista el frente, y ademas
 * escapa igual de bien que con amplitudes mayores (58/60). Si montas el
 * sensor fijo al chasis (FRONT_SENSOR_ON_NECK 0) puedes subirlo. */
#ifndef NECK_DRIVE_SWEEP_DEG
#define NECK_DRIVE_SWEEP_DEG    8
#endif

/* Anti-atasco */
#define NAV_MAX_ESCAPE_ATTEMPTS 5
#define NAV_STUCK_TIMEOUT_MS    22000UL /* timeout global de escape        */
#define NAV_SIMILAR_WINDOW_MS   7000UL  /* ventana para "misma situacion"  */
#define NAV_SIMILAR_TOL_CM      9.0f
#define NAV_RECOVER_PAUSE_MS    1500

/* ============================================================================
 * 8. CUELLO PAN / TILT
 * ==========================================================================*/
#define PAN_MIN_DEG             25
#define PAN_MAX_DEG             155
#define PAN_CENTER_DEG          90
#define TILT_MIN_DEG            55
#define TILT_MAX_DEG            135
#define TILT_CENTER_DEG         95

/* Anchos de pulso del SG90 (microsegundos) */
#define SERVO_US_MIN            600
#define SERVO_US_MAX            2400

/* Invierte el sentido de un servo si se movio al reves al montarlo */
#ifndef NECK_PAN_INVERT
#define NECK_PAN_INVERT         0
#endif
#ifndef NECK_TILT_INVERT
#define NECK_TILT_INVERT        0
#endif

/* Joystick */
#define JOY_DEADZONE            14      /* zona muerta (0..100)            */
#define JOY_MAX_RATE_DPS        75.0f   /* grados/segundo a fondo          */
#define JOY_TIMEOUT_MS          600     /* sin datos -> se para el cuello  */

/* Suavizado: limite de velocidad real del servo (grados/segundo) */
#define NECK_SLEW_DPS           130.0f
#define NECK_AUTO_SLEW_DPS      70.0f   /* mas lento en modo autonomo      */
#define NECK_JITTER_DEADBAND    0.45f   /* grados: evita vibracion         */

/* Prioridad usuario > IA */
#define NECK_USER_PRIORITY_MS   4000    /* la IA no toca el cuello durante
                                           4 s tras un toque del usuario   */
/* Barrido automatico de "mirar alrededor" en EXPLORE */
#define NECK_IDLE_SWEEP_MS      5200

/* ============================================================================
 * 9. CAMARA + IA
 * ==========================================================================*/
/* RGB565 permite que la IA lea los pixeles sin descomprimir JPEG.
 * El stream MJPEG se genera bajo demanda con frame2jpg().                 */
#ifndef CAM_FRAMESIZE
#define CAM_FRAMESIZE           FRAMESIZE_QVGA   /* 320x240 */
#endif
#ifndef CAM_XCLK_HZ
#define CAM_XCLK_HZ             16000000
#endif
#define CAM_STREAM_JPEG_QUALITY 14
#define CAM_FB_COUNT            2

/* La inferencia corre en una tarea aparte del core 0, con prioridad baja:
 * la navegacion y la seguridad SIEMPRE van por delante.                   */
#define AI_TASK_CORE            0
#define AI_TASK_PRIORITY        1
#define AI_TASK_STACK           6144
#define AI_PERIOD_MS            400     /* ~2.5 inferencias/s: suficiente  */
#define AI_DETECTION_COOLDOWN_MS 4000   /* mismo objeto -> 1 evento cada 4s*/
#define AI_DETECTION_TTL_MS     3000    /* deteccion caduca               */

/* Backend de vision. 0 = heuristico integrado (sin dependencias externas).
 * 1 = TensorFlow Lite Micro (requiere anadir esp-tflite-micro, ver README) */
#define AI_BACKEND_HEURISTIC    0
#define AI_BACKEND_TFLITE       1
#ifndef AI_BACKEND
#define AI_BACKEND              AI_BACKEND_HEURISTIC
#endif

/* Resolucion de trabajo del analisis heuristico */
#define AI_GRID_W               40
#define AI_GRID_H               30

/* ============================================================================
 * 10. FUSION CAMARA + DISTANCIA
 * ==========================================================================*/
#define FUSION_PERSON_NEAR_CM   90.0f   /* persona mas cerca -> frenar     */
#define FUSION_OBJECT_NEAR_CM   60.0f
#define FUSION_SLOW_FACTOR      0.55f   /* recorte de velocidad            */

/* ============================================================================
 * 11. SENSOR DE COLOR
 * ==========================================================================*/
#define COLOR_INTEGRATION_MS    154     /* 154 ms = ATIME 0xC0             */
#define COLOR_LED_WARMUP_MS     60
#define COLOR_AUTO_PERIOD_MS    6000    /* lectura de fondo periodica      */
#define COLOR_MIN_CLEAR         120     /* por debajo: demasiado oscuro    */

/* ============================================================================
 * 12. DHT11
 * ==========================================================================*/
#define DHT_PERIOD_MS           3000    /* el DHT11 no admite mas rapido   */
#define DHT_MAX_FAILS           5       /* tras esto se marca no disponible*/

/* ============================================================================
 * 13. OLED / CARA / MENSAJES
 * ==========================================================================*/
#define OLED_FRAME_MS           40      /* ~25 fps de animacion            */
#define OLED_MAX_PAGES_PER_FLUSH 2      /* refresco parcial no bloqueante  */

#define TYPE_CHAR_MS            42      /* velocidad del efecto typewriter */
#define TYPE_PAUSE_COMMA_MS     150
#define TYPE_PAUSE_PERIOD_MS    300
#define TYPE_PAUSE_ELLIPSIS_MS  420
#define MSG_HOLD_MS             1600    /* tiempo visible tras terminar    */
#define MSG_PAGE_GAP_MS         420     /* transicion entre paginas        */
#define MSG_QUEUE_LEN           4

/* Cooldown por categoria de frase (ms) */
#define PHRASE_COOLDOWN_MS      3500

/* Sentido con el que los ojos siguen al cuello. Ponlo a -1 si las pupilas
 * se mueven al reves que la cabeza. */
#define FACE_GAZE_PAN_SIGN      1
#define FACE_GAZE_TILT_SIGN     1

/* Parpadeo */
#define BLINK_MIN_MS            2600
#define BLINK_MAX_MS            6200
#define BLINK_DURATION_MS       130

/* ============================================================================
 * 14. TELEMETRIA WEB
 * ==========================================================================*/
#define TELEMETRY_PERIOD_MS     250     /* 4 Hz: fluido y barato           */
#define WS_MAX_CLIENTS          4

/* ============================================================================
 * 15. WATCHDOG
 * ==========================================================================*/
#define ENABLE_TASK_WDT         1
#define WDT_TIMEOUT_S           12

/* ============================================================================
 * 16. DEPURACION
 * ==========================================================================*/
#ifndef DEBUG_SERIAL
#define DEBUG_SERIAL            1
#endif

#if DEBUG_SERIAL
  #define LOGI(fmt, ...)  Serial.printf("[I] " fmt "\n", ##__VA_ARGS__)
  #define LOGW(fmt, ...)  Serial.printf("[W] " fmt "\n", ##__VA_ARGS__)
  #define LOGE(fmt, ...)  Serial.printf("[E] " fmt "\n", ##__VA_ARGS__)
#else
  #define LOGI(fmt, ...)  do {} while (0)
  #define LOGW(fmt, ...)  do {} while (0)
  #define LOGE(fmt, ...)  do {} while (0)
#endif

/* ============================================================================
 * 17. VERIFICACION DE CONFLICTOS EN TIEMPO DE COMPILACION
 * ==========================================================================*/
#if (MOT_LEFT_IN1 >= 26 && MOT_LEFT_IN1 <= 37) || \
    (MOT_LEFT_IN2 >= 26 && MOT_LEFT_IN2 <= 37) || \
    (MOT_RIGHT_IN3 >= 26 && MOT_RIGHT_IN3 <= 37) || \
    (MOT_RIGHT_IN4 >= 26 && MOT_RIGHT_IN4 <= 37)
  #error "Un pin del L298N invade el rango de flash/PSRAM interna (GPIO26-37)."
#endif
#if MOT_LEFT_IN1 == 19 || MOT_LEFT_IN1 == 20 || MOT_LEFT_IN2 == 19 || \
    MOT_LEFT_IN2 == 20 || MOT_RIGHT_IN3 == 19 || MOT_RIGHT_IN3 == 20 || \
    MOT_RIGHT_IN4 == 19 || MOT_RIGHT_IN4 == 20
  #error "Un pin del L298N invade el USB nativo (GPIO19/20)."
#endif
#if L298N_USE_ENABLE_PINS && ENABLE_SDCARD
  #error "No caben a la vez microSD y L298N con ENA/ENB: no quedan GPIO libres en el ESP32-S3. Deja ENABLE_SDCARD=0 o L298N_USE_ENABLE_PINS=0."
#endif
#if !ENABLE_SDCARD
  /* Con la SD desactivada, 38/39/40 quedan libres para el L298N. */
#else
  #if MOT_LEFT_IN1 == SD_PIN_CLK || MOT_LEFT_IN1 == SD_PIN_CMD || \
      MOT_LEFT_IN1 == SD_PIN_D0
    #error "El L298N choca con la microSD. Revisa docs/WIRING.md"
  #endif
#endif
