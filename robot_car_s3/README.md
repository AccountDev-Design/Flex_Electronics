# Carrito robótico ESP32-S3 N16R8

Carrito con **cámara de 5 MP**, **L298N** (4 motores DC en 2 canales),
**PCA9685 con 4 servos SG90** de suspensión y un **panel web** servido desde
el propio ESP32-S3 por Wi-Fi.

**Sin IMU y sin modelos de IA**: se conduce a mano desde el panel.

Carpeta de sketch de Arduino: ábrela tal cual con `robot_car_s3.ino`.

---

## Estado de la verificación — léelo antes de nada

| Comprobación | Resultado |
|---|---|
| Lógica de tracción (rampas, frenado, failsafe, desbordamiento de `millis()`) | ✅ 42/42 |
| Lógica de suspensión (calibración, recorrido, cuentas del PCA9685) | ✅ 34/34 |
| Panel web (HTML/JS ejecutado sobre un DOM de mentira) | ✅ 36/36 |
| Mapa de GPIO (conflictos con cámara, PSRAM, flash y USB) | ✅ 22 pines, 0 conflictos |
| Compilación de los módulos de hardware contra encabezados de mentira | ✅ sin avisos con `-Wall -Wextra` |
| **Compilación real para ESP32-S3 (xtensa)** | ❌ **no realizada** |
| **Pruebas en el carrito** | ❌ **no realizadas** |

Todo se ejecuta con `tools/host_tests/car/run_car.sh`.

> **Por qué no hay compilación real.** El entorno donde se escribió este
> firmware no tiene salida a `api.registry.platformio.org`, `dl.espressif.com`
> ni `espressif.github.io` (la política de red del proxy los rechaza con
> 403), así que no se pudo descargar ni la plataforma de PlatformIO ni el
> compilador xtensa. **Nadie ha compilado esto para el ESP32-S3 todavía, y
> nadie lo ha probado en la placa.**
>
> Lo que sí se hizo para no escribir a ciegas: descargar los **encabezados
> reales** de `esp32-camera` 2.0.4, `esp-idf` 4.4.7, `arduino-esp32` 2.0.17 y
> 3.0.7 y de la librería de Adafruit, y comprobar contra ellos cada firma,
> cada nombre de campo y cada enumerado que usa el firmware. Los stubs de
> `tools/host_tests/car/stubs/` se escribieron copiando a mano esas firmas.
>
> Eso detecta errores de tipos y de API. **No** detecta problemas de
> enlazado, de tamaño de binario ni nada que dependa del compilador real.
> Antes de subirlo al carrito, compílalo tú.

---

## Puesta en marcha

### Con el IDE de Arduino

1. Instala el soporte de placas **esp32** de Espressif (escrito contra la
   API de 2.0.17; el firmware también contempla la 3.x).
2. Instala desde el gestor de librerías **Adafruit PWM Servo Driver
   Library ≥ 2.4.0** (arrastra *Adafruit BusIO*). Es la **única**
   dependencia externa. Con una versión anterior no compila, y es a
   propósito: antes de la 2.4.0, `begin()` y `setPWM()` no devolvían
   resultado y el firmware no podría comprobar si el I²C ha respondido.
3. Placa: **ESP32S3 Dev Module**. Y en el menú Tools:

   | Opción | Valor | Por qué |
   |---|---|---|
   | USB CDC On Boot | **Enabled** | libera GPIO 43 (U0TXD) para el ENB |
   | Flash Size | 16MB | N16R8 |
   | PSRAM | **OPI PSRAM** | N16R8 lleva PSRAM octal |
   | Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) o similar | cabe de sobra |

4. Abre `robot_car_s3.ino` y sube.

### Con PlatformIO

```bash
pio run -d robot_car_s3
pio run -d robot_car_s3 -t upload
pio device monitor
```

### Después

1. Conecta el móvil a la red **`ESP32_Car_RC`**.
2. La contraseña está en `car_config.h` como marcador de posición
   (`CAMBIA-ESTA-CLAVE`): **cámbiala**. Si tiene menos de 8 caracteres el
   firmware **no levanta el AP** y lo dice por consola, en vez de dejar la
   red abierta sin avisar.
3. Abre **`http://192.168.4.1`**.

⚠ **El primer arranque, con las ruedas en el aire.** Y lee
[`docs/ROBOT_CAR_WIRING.md`](../docs/ROBOT_CAR_WIRING.md) antes de soldar:
hay dos cosas (los pull-down del L298N y el asunto de GPIO 43) que no se
pueden arreglar desde el código.

---

## Conexiones

Todo el detalle está en **[`docs/ROBOT_CAR_WIRING.md`](../docs/ROBOT_CAR_WIRING.md)**.
Resumen:

| Módulo | GPIO |
|---|---|
| Cámara (bus DVP) | 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18 |
| I²C del PCA9685 | SDA **21**, SCL **47** |
| L298N izquierdo | ENA **1**, IN1 **2**, IN2 **42** |
| L298N derecho | IN3 **41**, IN4 **40**, ENB **43** |
| Servos SG90 | canales 0–3 del PCA9685 (no gastan GPIO) |

El mapa se comprueba automáticamente con `check_pins.py`: ningún periférico
pisa los pines de la cámara, de la flash, de la PSRAM ni del USB, y no hay
ningún GPIO repetido.

---

## Arquitectura

`loop()` no tiene lógica: es un planificador. Cada módulo tiene un
`service()` que avanza un poco y devuelve el control. No hay ni un `delay()`
de espera ni un `while()` esperando a nadie.

```
núcleo 1 (loop)   rampas de los motores (100 Hz) → suspensión (50 Hz) → telemetría (4 Hz)
núcleo 0          Wi-Fi + servidor de control (puerto 80) + servidor de vídeo (puerto 81)
```

Mirar el vídeo **no puede** dejar sin atender un comando de conducción: son
dos servidores, dos tareas y dos sockets distintos, y las rampas de los
motores van en el otro núcleo.

### Módulos

| Archivo | Responsabilidad |
|---|---|
| `car_config.h` | **Todos** los pines y constantes ajustables |
| `drive_logic.*` | Rampas, modos de frenado, failsafe. **Sin hardware**: se prueba en el PC |
| `motors.*` | Escribe en el L298N. Protege el estado compartido entre núcleos |
| `suspension_map.*` | Calibración y conversión a cuentas del PCA9685. **Sin hardware** |
| `suspension.*` | I²C, PCA9685 y rampas de los 4 servos |
| `camera_stream.*` | Cámara y servidor MJPEG en el puerto 81 |
| `car_server.*` | Access Point, panel, API y WebSocket |
| `web_ui.h` | Panel web completo embebido (HTML + CSS + JS) |
| `hal_pwm.h` | Capa fina sobre el LEDC: mismo código con el core 2.x y el 3.x |

La separación entre `drive_logic` y `motors` (y entre `suspension_map` y
`suspension`) no es decorativa: es lo que permite probar en el PC justo lo
que más puede romper algo, con un reloj simulado y de forma repetible.

---

## Comunicación con el panel

**WebSocket** en el puerto 80 (`/ws`) para el control, con **respaldo
automático por HTTP** (`/api/cmd`, `/api/state`) si el WebSocket no llega a
abrirse. Se eligió `esp_http_server`, que ya viene en el core, en vez de
AsyncTCP/ESPAsyncWebServer: son dependencias externas cuya versión no se
podía verificar desde aquí.

Los comandos son texto corto — el navegador puede permitirse el JSON, el
ESP32-S3 no tiene por qué analizarlo cinco veces por segundo:

| Comando | Efecto |
|---|---|
| `M,<F\|B\|L\|R\|S>` | movimiento |
| `P` | latido (sólo renueva el failsafe si el carrito está parado) |
| `V,<0..255>` | tope de velocidad |
| `B,<F\|I>` | frenado: fricción simulada / inercia |
| `F,<duty/s>` | pendiente de la rampa de frenado |
| `X` / `R` | parada de emergencia / reanudar |
| `A,<del>,<tra>` | suspensión por ejes (−1 = no cambiar) |
| `G,<0..100>` | altura global |
| `W,<0..3>,<pct>` | una rueda concreta |
| `Z` | suspensión a la posición de reposo |
| `C,<framesize>` | resolución de la cámara |

La telemetría baja en JSON a 4 Hz.

---

## Seguridad

| Mecanismo | Qué hace |
|---|---|
| Arranque | `motorsPreInit()` es la **primera línea** de `setup()`: los 6 pines del L298N a nivel bajo antes del Wi-Fi y de la cámara |
| Tope de velocidad inicial | La lógica arranca con el tope a **0**: hasta que no se pide una velocidad, ninguna orden mueve nada |
| Failsafe | Si pasan **600 ms** sin órdenes, corte inmediato del PWM, sin rampa y sin importar el modo |
| Parado ≠ incomunicado | El panel distingue "parado" de "SIN ENLACE": son estados distintos en la telemetría |
| Latido | Un `P` **no** mantiene vivo un movimiento: rodando, sólo una orden real renueva el permiso |
| Cierre del panel | Si se cierra el WebSocket, el carrito para **sin esperar** al timeout |
| Cambio de sentido | Nunca se salta de un sentido al contrario: siempre se pasa por cero |
| Emergencia | Corta el PWM desde la propia tarea del servidor, sin esperar a `loop()`, y fuerza la reescritura para que ninguna carrera entre núcleos deje el valor antiguo puesto |
| Teclado y dedo | Una sola lista de controles pulsados: no pueden contradecirse |
| Foco perdido | Si la página deja de estar delante, se sueltan todos los controles |

El timeout es `DRIVE_CMD_TIMEOUT_MS` (600 ms) y el latido del navegador
`DRIVE_HEARTBEAT_MS` (200 ms). El timeout es de **tres latidos** a
propósito: con uno solo, un paquete perdido — que en Wi-Fi es lo normal —
pararía el carrito a cada rato.

---

## Modos de frenado

**Fricción simulada.** Al soltar, el PWM baja en rampa
(`DRIVE_FRICTION_DUTY_PER_S`, ajustable desde el panel) hasta parar. **No
reproduce el rozamiento real del terreno**: es una rampa de PWM, y la
interfaz lo dice con esas palabras.

**Sin fricción / Inercia.** Al soltar, el PWM se corta y las ruedas siguen
por inercia. La distancia depende del peso, de las ruedas y del suelo.

Se cambia de modo desde el panel, en caliente, sin reiniciar.

**Freno activo (IN1 = IN2): desactivado por defecto.** El motivo está en
`docs/ROBOT_CAR_WIRING.md`, sección 6 — resumido: la hoja de datos del L298
lo describe, pero el comportamiento de *tu* módulo con dos motores en
paralelo por canal no se puede afirmar sin medirlo.

---

## Cámara

- Sensor: **se pregunta, no se supone**. El panel enseña el nombre real
  (`OV5640`, `OV2640`, …) leído con `esp_camera_sensor_get_info()`.
- Resolución: se inicializa a **SVGA (800×600)** — ése es el techo — y
  arranca en **VGA (640×480)**. Desde el panel sólo se puede bajar de ahí:
  los buffers se reservaron en el arranque con el tamaño mayor.
- **No se transmite a 5 MP** y el porqué está en el documento de conexiones:
  tamaño de fotograma, ancho de banda del SoftAP, PSRAM y latencia.
- **JPEG directamente del sensor**: el ESP32-S3 no comprime nada.
- **Los fps del panel están medidos**, contando los fotogramas que salen de
  verdad. No hay ninguna cifra teórica en la interfaz.
- Zoom, espejo, volteo y giro se hacen **con CSS en el navegador**: el
  ESP32-S3 no procesa ni un fotograma de más. El zoom es **digital** sobre
  la imagen recibida, no óptico.
- Un solo espectador de vídeo a la vez.

---

## Pruebas en el PC

```bash
tools/host_tests/car/run_car.sh
```

Compila `drive_logic.cpp` y `suspension_map.cpp` **de verdad** (no copias) y
los ejercita con un reloj simulado; ejecuta el JavaScript del panel sobre un
DOM mínimo; comprueba el mapa de GPIO; y pasa por el compilador los módulos
que tocan hardware contra los stubs. También compila las variantes: core
3.x, freno activo activado y `esp_http_server` sin WebSocket.

### Qué garantizan estas pruebas

Que las rampas llegan donde deben y no se pasan; que un cambio de sentido
**nunca** salta de un signo al contrario sin pasar por cero; que el failsafe
salta al tiempo pedido y no antes; que el latido no mantiene vivo un
movimiento; que el desbordamiento de `millis()` (cada 49,7 días) no rompe
nada; que ninguna entrada, por absurda que sea, saca un servo de su
recorrido calibrado; y que cada botón del panel manda el comando correcto.

### Fallos corregidos durante el desarrollo

Los encontró la revisión del código, no las pruebas. Se apuntan porque
explican por qué algunas partes están escritas así:

- Con el freno activo compilado, al **soltarse** el freno no se reescribían
  los pines: el puente se habría quedado cortocircuitando el motor para
  siempre.
- `snprintf` devuelve lo que *habría* escrito, no lo que escribió. Ese valor
  se usaba tal cual como longitud de la trama WebSocket, lo que con un
  buffer corto habría leído fuera de él.
- La telemetría se enviaba desde `loop()`. Un cliente que deja de leer
  (móvil que se aleja) puede bloquear ese envío varios segundos, y con
  `loop()` bloqueado **las rampas y el failsafe de los motores dejan de
  ejecutarse**: justo lo contrario de lo que debe pasar al perder el enlace.
  Ahora `loop()` sólo encola el trabajo con `httpd_queue_work()`.

---

## Ajustes rápidos

Todo en `car_config.h`:

```c
#define AP_SSID                   "ESP32_Car_RC"
#define AP_PASSWORD               "CAMBIA-ESTA-CLAVE"   // cámbiala
#define DRIVE_CMD_TIMEOUT_MS      600    // failsafe de comunicación
#define DRIVE_MIN_DUTY            45     // por debajo el motor no gira
#define DRIVE_FRICTION_DUTY_PER_S 700    // rampa de frenado
#define SUSP_CAL_FL  { 1000, 1500, 2000, 0 }  // {min_us, centro, max_us, invertido}
#define CAM_FRAMESIZE_INIT        FRAMESIZE_SVGA  // techo de resolución
#define CAM_XCLK_HZ               20000000        // bájalo si ves rayas
#define PCA9685_OSC_HZ            25000000        // mídelo si los servos no centran
```
