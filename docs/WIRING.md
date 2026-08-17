# Conexiones del Robot IA (ESP32-S3 N16R8)

> Lee la sección **"El problema de los GPIO"** antes de soldar nada. El
> ESP32-S3 con cámara **no tiene pines de sobra**, y este documento explica
> exactamente por qué el L298N acabó donde acabó.

---

## 1. Pines que NO se pueden tocar

El módulo ESP32-S3-WROOM-1 **N16R8** usa internamente:

| GPIO      | Uso interno                          |
|-----------|--------------------------------------|
| 26 – 32   | Flash SPI de 16 MB                   |
| 33 – 37   | **PSRAM octal (OPI) de 8 MB**        |
| 19, 20    | USB nativo (D– / D+)                 |

Son 13 pines que sencillamente no existen para el usuario. En un N8R2 (PSRAM
*quad*) se liberarían 33–37, pero el N16R8 lleva PSRAM octal y los ocupa todos.

---

## 2. Cámara OV2640 (perfil por defecto: Freenove ESP32-S3-WROOM CAM)

**No modificar si la cámara ya funciona.**

| Señal  | GPIO | Señal | GPIO | Señal | GPIO |
|--------|------|-------|------|-------|------|
| XCLK   | 15   | D7    | 16   | D3    | 10   |
| SIOD   | 4    | D6    | 17   | D2    | 8    |
| SIOC   | 5    | D5    | 18   | D1    | 9    |
| VSYNC  | 6    | D4    | 12   | D0    | 11   |
| HREF   | 7    | PCLK  | 13   | PWDN / RESET | no usados |

Si tu placa es otra, cambia el perfil en `platformio.ini`:

```ini
build_flags = -DCAMERA_MODEL_XIAO_S3      ; o -DCAMERA_MODEL_ESP32S3_EYE
```

Los perfiles están en `src/config.h`, sección 2.1.

---

## 3. Sensores y periféricos (los que fijaste tú — sin cambios)

| Módulo             | Señal | GPIO |
|--------------------|-------|------|
| **I²C compartido** | SDA   | 21   |
|                    | SCL   | 14   |
| **TCS34725**       | LED   | 47   |
| **OLED 1.3"**      | —     | comparte SDA 21 / SCL 14 |
| **DHT11**          | DATA  | 2    |
| **Servo PAN**      | señal | 1    |
| **Servo TILT**     | señal | 42   |
| **HC-SR04 frontal**| TRIG  | 41   |
|                    | ECHO  | 43   |
| **HC-SR04 trasero**| TRIG  | 44   |
|                    | ECHO  | 48   |

### 3.1 Dirección I²C de la OLED
Se **detecta sola** en el arranque (prueba 0x3C y 0x3D). No hay que configurar nada.

### 3.2 Controlador de la OLED
Un panel de 1,3" casi siempre es **SH1106**, que es el valor por defecto.
Si al encender ves la imagen **desplazada 2 píxeles** o con basura en los
bordes, tu panel es SSD1306. No hace falta reprogramar: desde el navegador,

```
http://192.168.4.1/api/cmd?c=O,2      → cambia a SSD1306
http://192.168.4.1/api/cmd?c=O,1      → vuelve a SH1106
```

La elección se guarda en NVS y sobrevive a los reinicios.

### 3.3 ⚠ Divisores de tensión en los ECHO
El HC-SR04 saca **5 V** en ECHO y el ESP32-S3 **no es tolerante a 5 V**.
Divisor clásico en cada ECHO (41→43 y 44→48):

```
ECHO(5V) ──[ 1 kΩ ]──┬── GPIO del ESP32
                     │
                  [ 2 kΩ ]
                     │
                    GND
```

### 3.4 ⚠ GPIO 43 y 44 son el UART0
Son TX0/RX0. Quedan libres porque la consola sale por el **USB nativo**
(`ARDUINO_USB_CDC_ON_BOOT=1` en `platformio.ini`). Dos avisos:

- El *bootloader* de ROM escribe un mensaje por GPIO43 al arrancar. Con el
  divisor puesto no pasa nada, pero **no quites la resistencia serie**.
- Si algún día pones `ARDUINO_USB_CDC_ON_BOOT=0`, el UART0 recupera esos
  pines y los ultrasonidos dejan de funcionar.

---

## 4. El problema de los GPIO (por qué el L298N está donde está)

Haciendo cuentas de lo que queda libre:

```
Total GPIO usables en el ESP32-S3 ............ 0-21, 38-48
Menos flash + PSRAM (26-37) .................. ya descontados
Menos USB (19, 20) ........................... quedan 0-18, 21, 38-48
Menos cámara (4,5,6,7,8,9,10,11,12,13,15,16,17,18)
Menos tus sensores (1,2,14,21,41,42,43,44,47,48)
------------------------------------------------------------
LIBRES: 0, 3, 38, 39, 40, 45, 46      → sólo 7, y 4 son strapping
```

De esos 7: **0** es el pulsador BOOT, y **45 / 46** son *strapping* críticos
(45 selecciona la tensión de la flash; tirar de él al arrancar puede dejar la
placa sin arrancar). Quedan de verdad **38, 39, 40 y 3**.

### Decisión tomada

1. **La microSD se desactiva** (`ENABLE_SDCARD 0`). Ocupaba 38/39/40 y el
   firmware no necesita tarjeta para nada de lo pedido. Así esos tres pines
   pasan al L298N.
2. **El L298N se cablea a 4 hilos**, con PWM directo sobre IN1–IN4 y los
   **jumpers ENA y ENB puestos** (como vienen de fábrica). Esto da control
   independiente de sentido y velocidad por lado **usando 4 pines en vez de 6**.

| L298N | GPIO | Motores            |
|-------|------|--------------------|
| IN1   | 38   | lado izquierdo (+) |
| IN2   | 39   | lado izquierdo (–) |
| IN3   | 40   | lado derecho (+)   |
| IN4   | 3    | lado derecho (–)   |
| ENA   | jumper a 5 V | —          |
| ENB   | jumper a 5 V | —          |

Los 4 motores van emparejados: los dos de la izquierda a OUT1/OUT2 y los dos
de la derecha a OUT3/OUT4.

### ⚠ Resistencias de pull-down obligatorias

**Pon una resistencia de 10 kΩ a GND en cada una de las 4 entradas del L298N.**

Durante el *reset* los GPIO del ESP32 quedan en alta impedancia. Sin pull-down,
una entrada TTL flotante del L298N puede leerse como nivel alto y **un motor
arrancaría solo antes de que el firmware tome el control**. GPIO 3 además es
*strapping* (JTAG_SEL), así que su pull-down es doblemente recomendable.

```
GPIO ──┬── IN(x) del L298N
       │
    [ 10 kΩ ]
       │
      GND
```

El firmware refuerza esto: `motorsPreInit()` es **la primera instrucción de
`setup()`** y fuerza los cuatro pines a nivel bajo.

### Si de verdad necesitas la microSD

Pon `-DENABLE_SDCARD=1`. El L298N pasa a 3/45/46/0, que son **todos pines de
strapping**: es una configuración desaconsejada y hay que revisarla a mano.
La combinación `ENABLE_SDCARD=1` + `L298N_USE_ENABLE_PINS=1` no cabe y da
error de compilación.

---

## 5. Alimentación

- **Motores**: batería propia al `+12V` del L298N (o `+5V` si son motores de 5 V).
- **ESP32-S3**: alimentación separada o el regulador de 5 V del L298N.
- **GND común obligatorio** entre L298N, ESP32 y sensores.
- **Condensador de 470–1000 µF** en la entrada de potencia del L298N. Los
  arranques de 4 motores hunden la tensión y provocan reinicios del ESP32.
- Los servos SG90 **no** deben colgar del 3V3 del ESP32: van a 5 V con GND común.

---

## 6. Canales LEDC (PWM)

El ESP32-S3 tiene 8 canales y 4 temporizadores. Reparto:

| Canal | Uso                 | Frecuencia |
|-------|---------------------|------------|
| 0 – 3 | motores IN1–IN4     | 20 kHz     |
| 4 – 5 | servos PAN / TILT   | 50 Hz      |
| 7     | XCLK de la cámara   | 16 MHz     |

Queda el canal 6 libre. En modo ENA/ENB los motores sólo gastan los canales
0 y 1, liberando 2 y 3.

---

## 7. Calibración después de montar

| Constante (`src/config.h`) | Qué ajustar |
|---|---|
| `TURN_MS_PER_DEG` | **El más importante.** Manda girar 90° y mide lo que gira de verdad. `nuevo = actual × (90 / grados_reales)` |
| `MOTOR_MIN_DUTY_PCT` | Súbelo si a poca velocidad los motores zumban sin girar |
| `MOT_LEFT_INVERT` / `MOT_RIGHT_INVERT` | Ponlos a 1 si un lado gira al revés |
| `NECK_PAN_INVERT` / `NECK_TILT_INVERT` | Si el cuello se mueve al contrario del joystick |
| `PAN_MIN/MAX_DEG`, `TILT_MIN/MAX_DEG` | Límites mecánicos reales de tu soporte |
| `TCS_TRIM_R/G/B` | Si los colores salen sesgados |
| `FACE_GAZE_PAN_SIGN` | Si las pupilas miran al lado contrario que la cabeza |
