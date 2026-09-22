/**
 * car_config.h - Configuracion central del carrito ESP32-S3 (Flex Electronics).
 *
 * TODO parametro ajustable vive aqui. Ningun otro modulo declara constantes
 * de hardware. Todos usan #ifndef, asi que se pueden sobreescribir desde
 * platformio.ini con -DNOMBRE=valor sin tocar este archivo.
 *
 * Proyecto: carrito con camara 5 MP, L298N (4 motores en 2 canales),
 * PCA9685 + 4 servos SG90 de suspension y panel web por Wi-Fi propio.
 * NO lleva IMU ni modelos de IA: el control es manual desde la web.
 */
#pragma once

#include <Arduino.h>

/* ============================================================================
 * 0. IDENTIDAD
 * ==========================================================================*/
#define CAR_NAME            "FLEX CAR S3"
#define CAR_FW_VERSION      "1.0.0"

/* ============================================================================
 * 1. WIFI EN MODO ACCESS POINT
 * ----------------------------------------------------------------------------
 * El ESP32-S3 crea su propia red: no hace falta router ni Internet.
 * La contrasena de abajo es un MARCADOR DE POSICION, no una credencial real:
 * cambiala antes de usar el carrito (minimo 8 caracteres, o el AP quedara
 * abierto).
 * ==========================================================================*/
#ifndef AP_SSID
#define AP_SSID             "ESP32_Car_RC"
#endif
#ifndef AP_PASSWORD
#define AP_PASSWORD         "CAMBIA-ESTA-CLAVE"
#endif
#ifndef AP_CHANNEL
#define AP_CHANNEL          6
#endif
#ifndef AP_MAX_CLIENTS
#define AP_MAX_CLIENTS      3
#endif

/* IP del panel: http://192.168.4.1  (valor por defecto del SoftAP) */
#define AP_IP_OCTETS        192, 168, 4, 1
#define AP_GW_OCTETS        192, 168, 4, 1
#define AP_MASK_OCTETS      255, 255, 255, 0

#define HTTP_PORT           80      /* panel + WebSocket de control        */
#define STREAM_PORT         81      /* servidor SOLO para el video MJPEG   */

/* Maximo de clientes WebSocket a los que se difunde telemetria. */
#define WS_MAX_CLIENTS      3

/* ============================================================================
 * 2. MAPA DE GPIO  (fijado por el usuario, ver docs/ROBOT_CAR_WIRING.md)
 * ----------------------------------------------------------------------------
 * PINES INTOCABLES DEL MODULO ESP32-S3-WROOM-1 N16R8:
 *   GPIO 26..32  -> flash SPI interna de 16 MB
 *   GPIO 33..37  -> PSRAM octal (OPI) de 8 MB
 *   GPIO 19,20   -> USB nativo (D- / D+)
 * El enunciado del proyecto reserva 35, 36 y 37 para la PSRAM; en este
 * modulo el rango real que ocupa la PSRAM octal es 33..37. Este firmware no
 * usa NINGUNO de 26..37, asi que en la practica no hay conflicto.
 *
 * GPIO 4..18 -> bus de la camara. RESERVADOS, no se usan para nada mas.
 * ==========================================================================*/

/* ---- 2.1 Camara -----------------------------------------------------------
 * La camara es un modulo de 5 MP (sensor OV5640 en los modulos de 5 MP que
 * se venden con estas placas). El sensor NO se da por supuesto: se lee su
 * PID en el arranque con esp_camera_sensor_get() y se informa en el panel
 * de diagnostico.
 *
 * OV2640 (2 MP) y OV5640 (5 MP) comparten el mismo bus DVP de 8 bits y por
 * tanto el mismo conector y el mismo mapa de pines; lo que cambia son las
 * resoluciones disponibles y los registros internos, que resuelve el driver
 * esp32-camera. Lo que NO se puede dar por supuesto es que tengan las mismas
 * capacidades: ver camera_stream.cpp.
 *
 * Este mapa de pines es el perfil "Freenove ESP32-S3-WROOM CAM", que es el
 * que ya estaba documentado en este repositorio (src/config.h y
 * docs/WIRING.md) para la misma placa ESP32-S3 N16R8, y encaja con los
 * GPIO 4..18 que el proyecto reserva para la camara.
 *
 * >> VERIFICA ESTE MAPA CONTRA TU PLACA ANTES DE ENCENDER. <<
 * Si tu placa es otra, sustituye este bloque por el tuyo. Definiendo
 * CAM_PROFILE_CUSTOM desaparece el bloque de abajo y el compilador avisa de
 * cada CAM_PIN_* que falte: mejor un error de compilacion que una camara
 * cableada a ciegas. No hay forma de deducir estos pines por software.
 * --------------------------------------------------------------------------*/
#ifndef CAM_PROFILE_CUSTOM
  #define CAM_PIN_PWDN    -1     /* no cableado en este perfil */
  #define CAM_PIN_RESET   -1     /* no cableado en este perfil */
  #define CAM_PIN_XCLK    15
  #define CAM_PIN_SIOD     4     /* SCCB SDA */
  #define CAM_PIN_SIOC     5     /* SCCB SCL */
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

/* ---- 2.2 Bus I2C del PCA9685 ---------------------------------------------
 * Fijado por el usuario. NO MODIFICAR.                                      */
#define I2C_SDA_PIN         21
#define I2C_SCL_PIN         47
#define I2C_FREQ_HZ         400000UL     /* el PCA9685 admite hasta 1 MHz   */

/* Direccion del PCA9685. 0x40 es la de fabrica (A0..A5 sin puentear).
 * Si has puenteado alguna direccion, cambiala aqui. El arranque comprueba
 * que el chip responde en esta direccion antes de usarlo.                  */
#ifndef PCA9685_ADDR
#define PCA9685_ADDR        0x40
#endif

/* ---- 2.3 L298N -----------------------------------------------------------
 * Fijado por el usuario. NO MODIFICAR.
 *   Canal A (izquierdo) = los 2 motores del lado izquierdo en paralelo
 *   Canal B (derecho)   = los 2 motores del lado derecho  en paralelo
 *
 * IMPORTANTE (hardware):
 *  - Quita los jumpers ENA y ENB del modulo: aqui el PWM va por ENA/ENB.
 *  - Pon una resistencia de 10 kohm a GND en ENA, ENB, IN1..IN4. Durante el
 *    reset los GPIO quedan en alta impedancia y sin pull-down un motor
 *    podria arrancar solo.
 *  - GPIO 43 (ENB) es U0TXD: el cargador de arranque en ROM escupe ahi su
 *    log a 115200 baudios durante unos ms en cada reset. Ver
 *    docs/ROBOT_CAR_WIRING.md, seccion 5.
 * --------------------------------------------------------------------------*/
#define MOT_LEFT_ENA        1      /* PWM  canal izquierdo */
#define MOT_LEFT_IN1        2
#define MOT_LEFT_IN2        42
#define MOT_RIGHT_IN3       41
#define MOT_RIGHT_IN4       40
#define MOT_RIGHT_ENB       43     /* PWM  canal derecho (= U0TXD)          */

/* Invierte un lado si al cablearlo gira al reves. */
#ifndef MOT_LEFT_INVERT
#define MOT_LEFT_INVERT     0
#endif
#ifndef MOT_RIGHT_INVERT
#define MOT_RIGHT_INVERT    0
#endif

/* ============================================================================
 * 3. PWM (LEDC)
 * ----------------------------------------------------------------------------
 * El ESP32-S3 tiene 8 canales LEDC y 4 temporizadores en modo low-speed.
 * Reparto: ch0 = ENA, ch1 = ENB (comparten el timer 0, misma frecuencia y
 * resolucion, que es justo lo que queremos), ch7 + timer 3 = XCLK de la
 * camara. Los servos NO gastan canales: los genera el PCA9685.
 *
 * 20 kHz queda fuera del rango audible y es un valor comodo para el L298N.
 * Con 8 bits el slider de la web (0..255) es exactamente el duty: no hay
 * conversiones raras en medio.
 *
 * Limite real del LEDC: resolucion_max = log2(80 MHz / frecuencia).
 * A 20 kHz -> log2(4000) = 11,9 bits. Con 8 bits vamos sobrados.
 * ==========================================================================*/
#define MOTOR_PWM_FREQ_HZ   20000
#define MOTOR_PWM_BITS      8
#define MOTOR_PWM_MAX       ((1 << MOTOR_PWM_BITS) - 1)     /* 255 */

#define LEDC_CH_MOT_ENA     0
#define LEDC_CH_MOT_ENB     1
#define LEDC_CH_CAMERA      7
#define LEDC_TIMER_CAMERA   3

/* ============================================================================
 * 4. TRACCION
 * ==========================================================================*/
/* Duty por debajo del cual el motor no llega a girar (friccion estatica).
 * Se aplica solo a la CONSIGNA: la rampa de frenado si baja hasta 0.       */
#ifndef DRIVE_MIN_DUTY
#define DRIVE_MIN_DUTY          45
#endif
/* Velocidad maxima inicial del slider (0..255). */
#ifndef DRIVE_DEFAULT_MAX_DUTY
#define DRIVE_DEFAULT_MAX_DUTY  160
#endif
/* Al girar sobre su eje se recorta la velocidad: un giro a fondo es
 * practicamente incontrolable. Porcentaje de la velocidad maxima.          */
#ifndef DRIVE_TURN_SCALE_PCT
#define DRIVE_TURN_SCALE_PCT    85
#endif

/* Rampas, en unidades de duty por segundo (255 = fondo).
 *   ACCEL     : arranque suave, evita el pico de corriente del L298N.
 *   FRICTION  : deceleracion del modo "Friccion simulada".
 *   REVERSE   : paso por cero al cambiar de sentido (siempre se aplica,
 *               tambien en modo inercia: proteger el puente H no es opcional).
 * A 700 duty/s, frenar desde 255 tarda ~365 ms.                             */
#ifndef DRIVE_ACCEL_DUTY_PER_S
#define DRIVE_ACCEL_DUTY_PER_S      420
#endif
#ifndef DRIVE_FRICTION_DUTY_PER_S
#define DRIVE_FRICTION_DUTY_PER_S   700
#endif
#ifndef DRIVE_REVERSE_DUTY_PER_S
#define DRIVE_REVERSE_DUTY_PER_S    900
#endif
/* Margenes admitidos desde la web para la rampa de friccion (duty/s). */
#define DRIVE_FRICTION_MIN_RATE     120
#define DRIVE_FRICTION_MAX_RATE     2000

/* ---- Freno activo ---------------------------------------------------------
 * DESACTIVADO por defecto y a proposito.
 *
 * La hoja de datos del L298 de ST describe la parada rapida ("fast motor
 * stop") con EN a nivel alto e IN1 = IN2, que cortocircuita el motor contra
 * si mismo. Eso es lo que dice el chip; lo que NO se puede dar por supuesto
 * es como se comporta TU modulo concreto (clones con diodos distintos,
 * cableado de los 2 motores en paralelo por canal, motores de mas corriente
 * de la que aguanta el puente...). Un freno activo mal dimensionado mete un
 * pico de corriente por el puente H.
 *
 * Sin poder medirlo en hardware, este firmware frena SOLO bajando el PWM.
 * Si has comprobado tu modulo y quieres freno activo, compila con
 * -DL298N_ALLOW_ACTIVE_BRAKE=1 y lee docs/ROBOT_CAR_WIRING.md seccion 6.
 * --------------------------------------------------------------------------*/
#ifndef L298N_ALLOW_ACTIVE_BRAKE
#define L298N_ALLOW_ACTIVE_BRAKE    0
#endif
/* Si activas el freno activo: cuanto tiempo se mantiene tras llegar a cero.
 * Dejar el puente cortocircuitando el motor indefinidamente solo lo
 * calienta. */
#ifndef DRIVE_BRAKE_HOLD_MS
#define DRIVE_BRAKE_HOLD_MS         400
#endif

/* ============================================================================
 * 5. SEGURIDAD: FAILSAFE DE COMUNICACION
 * ----------------------------------------------------------------------------
 * El navegador renueva el comando activo cada DRIVE_HEARTBEAT_MS mientras
 * el dedo sigue sobre el boton. Si pasan DRIVE_CMD_TIMEOUT_MS sin recibir
 * nada, el carrito para SOLO y lo marca como "comunicacion perdida", que es
 * un estado distinto de "el usuario ha soltado el boton".
 *
 * El timeout debe ser >= 2 latidos: con uno solo, un paquete perdido
 * (normal en Wi-Fi) pararia el carrito a cada rato.
 * ==========================================================================*/
#ifndef DRIVE_CMD_TIMEOUT_MS
#define DRIVE_CMD_TIMEOUT_MS    600
#endif
#ifndef DRIVE_HEARTBEAT_MS
#define DRIVE_HEARTBEAT_MS      200
#endif

/* ============================================================================
 * 6. SUSPENSION (PCA9685 + 4 SG90)
 * ----------------------------------------------------------------------------
 * Canales del PCA9685:
 *   0 = delantera izquierda   1 = delantera derecha
 *   2 = trasera izquierda     3 = trasera derecha
 *
 * CALIBRACION: los SG90 NO son todos iguales, ni el brazo de la suspension
 * queda igual montado en las 4 ruedas. Cada canal tiene sus propios anchos
 * de pulso minimo / centro / maximo, en microsegundos.
 *
 * Los valores de abajo son CONSERVADORES a proposito (1000..2000 us, o sea
 * unos +-45 grados alrededor del centro) para no forzar mecanicamente la
 * suspension en el primer arranque. Un SG90 admite tipicamente 500..2400 us,
 * pero eso es el limite del SERVO, no el de tu chasis: abre el recorrido
 * poco a poco comprobando que el brazo no hace tope.
 * ==========================================================================*/
#define SUSP_SERVO_COUNT        4
#define SUSP_CH_FRONT_LEFT      0
#define SUSP_CH_FRONT_RIGHT     1
#define SUSP_CH_REAR_LEFT       2
#define SUSP_CH_REAR_RIGHT      3

#define SUSP_PWM_FREQ_HZ        50      /* ~50 Hz = periodo de 20 ms        */

/* Oscilador interno del PCA9685. La hoja de datos dice 25 MHz, pero cada
 * placa se desvia un poco y eso desplaza TODAS las posiciones. Si mides la
 * salida con un osciloscopio y no da 50 Hz exactos, corrige:
 *      valor_nuevo = PCA9685_OSC_HZ * (50 / frecuencia_medida)
 * Los ejemplos de servo de Adafruit usan 27000000 porque es lo que midieron
 * en sus placas. Aqui se deja el valor de la hoja de datos: es lo unico que
 * se puede afirmar sin medir la tuya.                                     */
#ifndef PCA9685_OSC_HZ
#define PCA9685_OSC_HZ          25000000UL
#endif

/* Topes absolutos de seguridad: ninguna calibracion puede salirse de aqui. */
#define SUSP_US_HARD_MIN        700
#define SUSP_US_HARD_MAX        2300

/* Calibracion por canal: {min_us, centro_us, max_us, invertido}.
 * "min" = carroceria abajo, "max" = carroceria arriba. Si una rueda sube
 * cuando las demas bajan, pon su campo "invertido" a 1.                    */
#ifndef SUSP_CAL_FL
#define SUSP_CAL_FL     { 1000, 1500, 2000, 0 }
#endif
#ifndef SUSP_CAL_FR
#define SUSP_CAL_FR     { 1000, 1500, 2000, 1 }   /* espejo del lado izq.  */
#endif
#ifndef SUSP_CAL_RL
#define SUSP_CAL_RL     { 1000, 1500, 2000, 0 }
#endif
#ifndef SUSP_CAL_RR
#define SUSP_CAL_RR     { 1000, 1500, 2000, 1 }
#endif

/* Posicion de reposo, en % de recorrido (0 = abajo, 50 = centro, 100 = arriba) */
#ifndef SUSP_DEFAULT_PCT
#define SUSP_DEFAULT_PCT        50.0f
#endif

/* Velocidad maxima del servo, en % de recorrido por segundo. Limitarla
 * evita tirones y picos de corriente con los 4 servos moviendose a la vez.
 * 60 %/s = recorrido completo en ~1,7 s.                                   */
#ifndef SUSP_SLEW_PCT_PER_S
#define SUSP_SLEW_PCT_PER_S     60.0f
#endif

/* Por debajo de esta diferencia no se reescribe el canal: evita que el
 * servo vibre persiguiendo decimas de microsegundo.                        */
#define SUSP_DEADBAND_US        4

/* Periodo de refresco de los servos (ms). 20 ms = 1 trama de 50 Hz. */
#define SUSP_SERVICE_MS         20

/* ============================================================================
 * 7. CAMARA Y STREAMING
 * ----------------------------------------------------------------------------
 * Por que NO se transmite a 5 MP (2592x1944): ver camera_stream.cpp y el
 * README. Resumen: un JPEG de 5 MP son cientos de KB por fotograma y el
 * SoftAP no da ese ancho de banda de forma estable.
 *
 * CAM_FRAMESIZE_INIT es el TAMANO MAXIMO que se podra usar: el driver
 * reserva los buffers en el arranque con este tamano, asi que desde la web
 * solo se puede BAJAR de ahi, nunca subir.
 * ==========================================================================*/
#ifndef CAM_FRAMESIZE_INIT
#define CAM_FRAMESIZE_INIT      FRAMESIZE_SVGA      /* 800x600 */
#endif
#ifndef CAM_FRAMESIZE_DEFAULT
#define CAM_FRAMESIZE_DEFAULT   FRAMESIZE_VGA       /* 640x480 */
#endif
/* XCLK. 20 MHz es el valor habitual para OV2640 y OV5640 en el S3.
 * Si ves fotogramas rotos o rayados, prueba 16 o 10 MHz.                   */
#ifndef CAM_XCLK_HZ
#define CAM_XCLK_HZ             20000000
#endif
#ifndef CAM_JPEG_QUALITY
#define CAM_JPEG_QUALITY        12      /* 0..63, menor = mas calidad      */
#endif
#ifndef CAM_FB_COUNT
#define CAM_FB_COUNT            2
#endif
/* Pausa minima entre fotogramas del stream (ms). Cede CPU a la pila de red
 * y pone un techo a los fotogramas por segundo. 0 = sin limite artificial. */
#ifndef CAM_STREAM_PACE_MS
#define CAM_STREAM_PACE_MS      5
#endif
/* Fallos seguidos de captura antes de cortar la conexion del stream. */
#define CAM_STREAM_MAX_FAILS    40

/* ============================================================================
 * 8. BUCLE Y TELEMETRIA
 * ==========================================================================*/
#define TELEMETRY_PERIOD_MS     250     /* 4 Hz: suficiente para la vista  */
#define MOTOR_SERVICE_MS        10      /* 100 Hz para las rampas          */

/* ============================================================================
 * 9. DEPURACION
 * ----------------------------------------------------------------------------
 * 0 = silencio absoluto por el puerto serie. Solo se imprimen errores de
 * inicializacion y cambios de estado importantes; nada periodico.
 * ==========================================================================*/
#ifndef CAR_DEBUG
#define CAR_DEBUG               1
#endif

#if CAR_DEBUG
  #define LOGI(fmt, ...)  Serial.printf("[i] " fmt "\n", ##__VA_ARGS__)
  #define LOGW(fmt, ...)  Serial.printf("[!] " fmt "\n", ##__VA_ARGS__)
  #define LOGE(fmt, ...)  Serial.printf("[X] " fmt "\n", ##__VA_ARGS__)
#else
  #define LOGI(fmt, ...)  do {} while (0)
  #define LOGW(fmt, ...)  do {} while (0)
  #define LOGE(fmt, ...)  do {} while (0)
#endif
