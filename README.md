# Robot / Carro Inteligente con IA — ESP32-S3 N16R8

Firmware completo para un robot con cámara de 2 MP, navegación autónoma,
control desde el móvil por Wi-Fi propio, cuello Pan/Tilt y una OLED con cara
animada y personalidad.

**Sin librerías externas.** Todos los drivers (OLED SH1106/SSD1306, TCS34725,
DHT11, servos, L298N) están escritos dentro del proyecto. Sólo se usa lo que
ya trae el core de `arduino-esp32`: `Wire`, `WiFi`, `Preferences`,
`esp_camera` y `esp_http_server`. Así el proyecto compila siempre, sin
depender de que una librería de terceros siga existiendo o cambie de API.

---

## Proyectos de este repositorio

| Carpeta | Proyecto |
|---|---|
| `src/` + `platformio.ini` (raíz) | **Robot IA** — el que describe el resto de este documento |
| [`robot_car_s3/`](robot_car_s3) | **Carrito robótico**: cámara 5 MP, L298N con 4 motores, PCA9685 con 4 servos de suspensión y panel web. Sin IMU y sin IA, control manual. Ver [`robot_car_s3/README.md`](robot_car_s3/README.md) y [`docs/ROBOT_CAR_WIRING.md`](docs/ROBOT_CAR_WIRING.md) |

Son **dos proyectos independientes**: cada uno tiene su `platformio.ini`, su
mapa de pines y sus pruebas. Compilar o modificar uno no toca al otro.

---

## Estado de la verificación

| Comprobación | Resultado |
|---|---|
| Compilación real para ESP32-S3 (arduino-esp32 2.0.17) | ✅ sin errores ni avisos con `-Wall -Wextra` |
| Uso de RAM | 20,6 % (67 KB de 320 KB) |
| Uso de Flash | 13,4 % (875 KB de 6,5 MB) |
| Pruebas de navegación en simulador | ✅ 16/16 |
| Pruebas de OLED (typewriter, paginado, tildes) | ✅ 10/10 |
| Escape de rincón (60 arranques × 120 s) | ✅ 60/60, **0 choques** |
| Caja cerrada sin salida (30 × 90 s) | ✅ **0 choques**, 0 bloqueos de estado |

Las pruebas se ejecutan en el PC con `tools/host_tests/run.sh`: compilan
los módulos **reales** del firmware contra un simulador 2D.

> **Nota honesta:** todo lo anterior es compilación y simulación. El firmware
> **no se ha podido probar sobre el robot físico** desde aquí. Antes de soltarlo
> a rodar, revisa la sección de calibración de `docs/WIRING.md` — sobre todo
> `TURN_MS_PER_DEG`, que depende de tus motores y ruedas.

---

## Puesta en marcha

```bash
pio run              # compilar
pio run -t upload    # grabar
pio device monitor   # consola (por USB nativo)
```

Después:

1. En el móvil, busca la red Wi-Fi **`Robot_IA_S3`**
2. Contraseña: **`RobotIA2026`**
3. Abre **`http://192.168.4.1`**

No hace falta router ni Internet: el ESP32 crea su propia red. El robot
funciona en modo autónomo aunque no haya ningún móvil conectado.

En la OLED verás la secuencia de arranque: `ROBOT IA` → `Creando WiFi...` →
`WiFi listo / Robot_IA_S3 / 192.168.4.1` → y luego la cara.

---

## Conexiones

Todo el detalle está en **[`docs/WIRING.md`](docs/WIRING.md)**. Resumen:

| Módulo | GPIO |
|---|---|
| I²C (OLED + TCS34725) | SDA **21**, SCL **14** |
| LED del TCS34725 | **47** |
| DHT11 | **2** |
| Servos cuello | PAN **1**, TILT **42** |
| HC-SR04 frontal | TRIG **41**, ECHO **43** |
| HC-SR04 trasero | TRIG **44**, ECHO **48** |
| Cámara OV2640 | 4,5,6,7,8,9,10,11,12,13,15,16,17,18 |
| **L298N** (definido por este firmware) | IN1 **38**, IN2 **39**, IN3 **40**, IN4 **3** |

⚠ **Dos cosas imprescindibles antes de encender:**
1. **Divisor de tensión en los dos ECHO** (el HC-SR04 saca 5 V).
2. **Pull-down de 10 kΩ en las 4 entradas del L298N**, o un motor puede
   arrancar solo durante el reset.

### ¿Por qué el L298N ahí?

El repositorio estaba vacío, así que no había configuración previa que
respetar. Entre la cámara (14 pines), la PSRAM octal, la flash, el USB y tus
sensores, **sólo quedaban 7 GPIO libres y 4 de ellos son *strapping***. La
solución fue desactivar la microSD (no la pedía ninguna función) y cablear el
L298N a 4 hilos con PWM sobre IN1–IN4 y los jumpers ENA/ENB puestos. El
razonamiento completo está en `docs/WIRING.md`, sección 4.

---

## Arquitectura

`loop()` **no tiene lógica**: es sólo un planificador. Cada subsistema tiene
un `service()` que avanza un poco y devuelve el control enseguida. No hay ni
un `delay()` ni un `while()` esperando a un sensor.

```
core 1  (loop)   ultrasonidos → navegación → motores → servos → OLED → web
core 0           Wi-Fi, servidor HTTP/WebSocket, tarea de visión (prioridad 1)
```

La visión va en el core 0 con la prioridad más baja: **ver es importante,
pero no chocar lo es más**, así que la navegación nunca espera a la cámara.

### Orden de autoridad

```
1. STOP de emergencia de la web     ← corta el PWM al instante
2. Sensores de seguridad HC-SR04    ← POR ENCIMA de la IA, siempre
3. Máquina de estados de navegación
4. Cámara / IA                      ← sólo sugiere: baja velocidad y comenta
```

### Módulos

| Archivo | Responsabilidad |
|---|---|
| `config.h` | **Todos** los pines y constantes ajustables |
| `robot_state.*` | Estado compartido, protegido con mutex |
| `motors.*` | L298N, rampa de aceleración, parada de emergencia |
| `ultrasonic.*` | Los 2 HC-SR04, planificador que nunca los solapa |
| `servos.*` | Cuello Pan/Tilt, joystick proporcional, arbitraje IA/usuario |
| `navigation.*` | Máquina de estados + anti-atasco |
| `camera_ai.*` | Cámara y tarea de inferencia |
| `ai_detector.h` | Interfaz para poder cambiar de modelo |
| `detector_heuristic.cpp` | Detector integrado (movimiento) |
| `detector_tflite.cpp` | Backend opcional TensorFlow Lite Micro |
| `color_sensor.*` | TCS34725, driver propio no bloqueante |
| `environment_sensor.*` | DHT11 por interrupciones, sin bloquear |
| `oled_driver.*` | SH1106/SSD1306 con refresco **parcial** por páginas |
| `oled_face.*` | Cara animada, typewriter, prioridades |
| `font5x7.h` | Fuente + glifos castellanos (á é í ó ú ñ ¿ ¡ °) |
| `messages.*` | Personalidad: frases variables y compuestas |
| `web_server.*` | SoftAP, panel, API y WebSocket |
| `web_page.h` | Interfaz web completa embebida |

---

## Cómo se cumplen los puntos delicados

**Nada bloquea.** El DHT11 no usa la librería clásica (que se come 25 ms con
las interrupciones cortadas): aquí se baja la línea, se vuelve a `loop()`, y
una ISR apunta marcas de tiempo que se decodifican después en frío. Los
HC-SR04 miden por interrupción, sin `pulseIn()`.

**Los dos HC-SR04 nunca suenan a la vez.** Un planificador dispara el
delantero, espera a que su eco termine del todo, deja 35 ms de separación y
sólo entonces dispara el trasero.

**La OLED no se repinta entera.** Se dibuja en un buffer, se compara con el
fotograma anterior y sólo se mandan por I²C las páginas cuyos píxeles hayan
cambiado de verdad — y como mucho 2 por vuelta de `loop()`. Animar los ojos
toca 2 páginas de 8.

**El joystick es proporcional de verdad.** Los ejes X e Y se integran por
separado como velocidad, así que una diagonal mueve **los dos servos a la vez**
y cuanto más lejos del centro, más rápido va el cuello. No son 8 botones.

**El usuario manda sobre el cuello.** En cuanto tocas el joystick, la IA no
puede mover los servos durante 4 s. No hay pelea.

**El STOP es inmediato y no revive.** Corta el PWM desde la propia tarea del
servidor web y, además, marca una bandera para repetir la escritura en la
siguiente vuelta — sin eso, una carrera entre núcleos podía dejar el último
valor antiguo escrito y el motor girando.

**Failsafe de control manual.** El navegador reenvía el comando cada 250 ms;
si pasan 700 ms sin noticias, el robot para. Un paquete perdido no lo deja
avanzando para siempre. Si el móvil se desconecta del AP, también para.

**Anti-atasco con memoria.** El robot recuerda intentos, hacia dónde giró y
si el obstáculo se parece al anterior. Los giros escalan (35° → 70° → 95° →
150° → 175°), y hay un `RECOVER` que cambia de estrategia por completo. El
azar sólo entra cuando los dos lados miden parecido o cuando lo de antes no
funcionó: **primero mira los sensores, luego decide**. Verificado en
simulación: 0 bloqueos en 30 cajas cerradas de 90 s.

---

## Visión: qué detecta de verdad

Aquí conviene ser claro para no prometer de más.

### Backend por defecto: heurístico (`AI_BACKEND_HEURISTIC`)

**No es una red neuronal.** Es visión clásica: modela el fondo, busca lo que
se mueve, saca la mancha más grande y la clasifica por tamaño y proporciones.

| Etiqueta | Qué es | Confianza máx. |
|---|---|---|
| `person` | silueta alta y estrecha en movimiento | 0,70 |
| `obstacle` | masa ancha que ocupa buena parte del encuadre | 0,75 |
| `moving` | algo que se mueve sin identificar | 0,60 |

**No reconoce botellas, sillas ni objetos quietos**, y por eso no los declara
en `supportedLabels()`. Se eligió así porque funciona siempre y no obliga a
descargar nada. Decir "silla al 87 %" con esto sería mentir.

### Backend opcional: TensorFlow Lite Micro

`src/detector_tflite.cpp` está escrito contra la API real de TFLM. Para
activarlo hacen falta dos cosas que **no** vienen en el core:

```ini
build_flags = -DAI_BACKEND=1
lib_deps    = https://github.com/espressif/esp-tflite-micro.git
```

…y un modelo convertido a `src/model_data.h`. El modelo `person_detect` de
los ejemplos de TFLM distingue **sólo** persona / no persona.

> Este backend **no se ha podido compilar aquí** (el proxy de red de este
> entorno bloquea la descarga de la librería). Va desactivado por defecto y
> no afecta a la compilación normal.

Cambiar de modelo no obliga a tocar nada más: todo pasa por la interfaz
`ObjectDetector`, y `messages.cpp` ya sabe convertir etiquetas nuevas
(`bottle`, `chair`, …) a castellano con su artículo.

### Fusión cámara + ultrasonido

La cámara aporta **el qué** y el ultrasonido **lo urgente que es**:

- `person` a 250 cm → sólo comenta: *"Hola, veo a alguien."*
- `person` a 60 cm → baja la velocidad: *"Estás muy cerca, freno."*
- `obstacle` a 31 cm → frena y busca ruta

**La IA nunca decide sola frenar.** Puede pedir bajar la velocidad, nunca
subirla, y el HC-SR04 tiene siempre la última palabra.

---

## Panel de control

Interfaz táctil, oscura y responsive, embebida en el firmware.

- **Telemetría en vivo** por WebSocket a 4 Hz, con **caída automática a
  sondeo HTTP** si el WebSocket falla. Nunca recarga la página.
- **Joystick circular** del cuello, proporcional en 2 ejes.
- **Cruceta** de movimiento con `STOP` de máxima prioridad.
- **Slider de velocidad** 0–100 %.
- Botones: `MANUAL`, `AUTÓNOMO`, `CENTRAR CUELLO`, `LEER COLOR`,
  `TEMPERATURA`, `HUMEDAD`, `VER CÁMARA`, `DETENER TODO`.
- Avisos si algún sensor deja de responder.

El vídeo va en el **puerto 81**, en un servidor aparte: mirar la cámara nunca
deja al panel de control sin responder.

### API HTTP (por si quieres automatizar)

```
GET /api/telemetry          → JSON con todo el estado
GET /api/cmd?c=<comando>    → mismo protocolo que el WebSocket
```

| Comando | Efecto |
|---|---|
| `J,<x>,<y>` | joystick del cuello, −100..100 |
| `M,<F\|B\|L\|R\|S>` | movimiento |
| `S,<0..100>` | velocidad |
| `D,<A\|M>` | modo autónomo / manual |
| `C` `K` `T` `H` | centrar cuello / color / temperatura / humedad |
| `X` `R` | parada de emergencia / reanudar |
| `O,<1\|2>` | controlador OLED (SH1106 / SSD1306) |

---

## Tolerancia a fallos

Ningún sensor secundario puede parar el robot:

| Falla | Qué pasa |
|---|---|
| Cámara | La tarea de visión reintenta cada 10 s. Sensores y control manual siguen igual |
| DHT11 | Se marca no disponible; la navegación ni se entera |
| TCS34725 | Color pasa a `desconocido` |
| OLED | El robot funciona a ciegas; el panel web sigue entero |
| **HC-SR04 frontal** | **El robot PARA.** Sin sensor de seguridad no se circula |
| Móvil desconectado | Se paran los motores; se puede volver a activar autonomía |
| Cuelgue general | Watchdog de 12 s sobre el bucle principal |

---

## Pruebas en el PC

```bash
tools/host_tests/run.sh
```

Compila `navigation.cpp` y `oled_face.cpp` **de verdad** (no copias) contra un
`Arduino.h` de mentira y un simulador 2D con trazado de rayos, y comprueba:
que no choca, que el anti-atasco se dispara, que ningún estado se cuelga, que
el `STOP` y el failsafe funcionan, y que los mensajes se parten bien en
páginas con las tildes intactas.

Este banco de pruebas fue el que detectó un fallo real: con el vaivén de
cabeza a 18° mientras circulaba, el HC-SR04 (que va montado sobre el servo
PAN) dejaba de vigilar el frente.

| Amplitud del vaivén | Choques en 60 arranques |
|---|---|
| 0° | 0 |
| **8° (valor final)** | **0** |
| 18° | 173 |
| 30° | 1627 |

Por eso `NECK_DRIVE_SWEEP_DEG` vale 8: el robot conserva la "vidilla" de mirar
alrededor y escapa igual de bien (58/60), pero sin perder de vista el frente.

---

## Ajustes rápidos

Todo en `src/config.h`. Los más habituales:

```c
#define AP_SSID              "Robot_IA_S3"
#define AP_PASSWORD          "RobotIA2026"
#define TURN_MS_PER_DEG      7.5f    // ¡calíbralo! ver docs/WIRING.md
#define NAV_OBSTACLE_STOP_CM 28.0f   // freno total
#define AUTO_MAX_SPEED_PCT   70      // tope en autónomo
#define JOY_MAX_RATE_DPS     75.0f   // velocidad del cuello a fondo
#define TYPE_CHAR_MS         42      // velocidad del typewriter
```
