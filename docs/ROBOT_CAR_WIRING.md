# Conexiones del carrito robótico (ESP32-S3 N16R8)

Firmware: [`robot_car_s3/`](../robot_car_s3) · Todos los pines y constantes
salen de [`robot_car_s3/car_config.h`](../robot_car_s3/car_config.h).

> **Lee la sección 5 antes de soldar.** GPIO 43 no es un pin cualquiera, y
> la sección 6 explica por qué el freno activo viene desactivado.

---

## 1. Pines que no se pueden tocar

El módulo ESP32-S3-WROOM-1 **N16R8** usa internamente:

| GPIO    | Uso interno                      |
|---------|----------------------------------|
| 26 – 32 | Flash SPI de 16 MB               |
| 33 – 37 | **PSRAM octal (OPI) de 8 MB**    |
| 19, 20  | USB nativo (D– / D+)             |

El enunciado del proyecto reserva **35, 36 y 37** para la PSRAM. En este
módulo concreto la PSRAM octal ocupa de hecho **33 a 37**: son dos pines más
de los que decía el enunciado. No hay que cambiar nada por eso — este
firmware no usa ninguno de 26 a 37 —, pero conviene saberlo antes de
intentar añadir un sensor "en un pin libre".

Además, **GPIO 4 a 18** quedan reservados para el bus de la cámara.

Contando todo, en esta placa quedan libres para el usuario:
**0, 1, 2, 3, 21, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48**. De esos,
**0, 3, 45 y 46 son pines de *strapping*** (deciden cómo arranca el chip) y
es mejor no usarlos para nada que esté conectado en el reset. El mapa de
este proyecto no usa ninguno de los cuatro.

---

## 2. Cámara de 5 MP

### 2.1 Qué sensor es

El módulo es de 5 MP, que en estas placas es un **OV5640**. El firmware **no
lo da por supuesto**: en el arranque lee el identificador del sensor con
`esp_camera_sensor_get()` / `esp_camera_sensor_get_info()` y enseña en el
panel de diagnóstico el nombre real de lo que ha encontrado. Si pone
`OV2640`, tu módulo es de 2 MP aunque la caja dijera otra cosa.

Lo que **sí** comparten OV2640 y OV5640: el bus DVP de 8 bits, y por tanto
el conector y el mapa de pines. Lo que **no**: las resoluciones, los
registros internos y el comportamiento del reloj XCLK. De eso se encarga el
driver `esp32-camera`, y por eso el firmware pregunta al sensor cuál es su
resolución máxima en vez de suponerla.

### 2.2 Mapa de pines

Perfil por defecto: **Freenove ESP32-S3-WROOM CAM**, que es el que ya estaba
documentado en este repositorio para la misma placa (ver
[`WIRING.md`](WIRING.md) del proyecto Robot IA).

| Señal | GPIO | Señal | GPIO | Señal | GPIO |
|-------|------|-------|------|-------|------|
| XCLK  | 15   | D7    | 16   | D3    | 10   |
| SIOD  | 4    | D6    | 17   | D2    | 8    |
| SIOC  | 5    | D5    | 18   | D1    | 9    |
| VSYNC | 6    | D4    | 12   | D0    | 11   |
| HREF  | 7    | PCLK  | 13   | PWDN / RESET | no cableados |

⚠ **Verifica este mapa contra tu placa antes de encender.** No hay forma de
deducir los pines de la cámara por software: si tu placa es otra, cambia el
bloque de la sección 2.1 de `car_config.h` por el tuyo. Definiendo
`CAM_PROFILE_CUSTOM` desaparece el bloque por defecto y el compilador te
avisa de cada `CAM_PIN_*` que falte, que es justo lo que interesa: mejor un
error de compilación que una cámara cableada a ciegas. Un mapa equivocado se manifiesta como `esp_camera_init fallo`
en la consola y como "Cámara: no disponible" en el panel.

Fíjate en que este perfil usa 14 pines y deja **GPIO 14 libre**. El proyecto
lo reserva igualmente para la cámara, así que el firmware no lo usa para
nada.

### 2.3 Resolución: por qué no se transmite a 5 MP

| Motivo | Detalle |
|---|---|
| Tamaño del fotograma | Un JPEG de 2592×1944 son cientos de KB. A 10 fps serían varios MB/s. |
| Ancho de banda | El SoftAP del ESP32-S3 no sostiene ese caudal de forma estable con un móvil conectado. |
| PSRAM | Dos buffers de esa resolución se comen una parte enorme de los 8 MB y fragmentan la memoria. |
| Latencia | Cuanto más grande el fotograma, más tarda en llegar; conducir con retardo es peor que conducir con menos píxeles. |

Configuración elegida:

- **Se inicializa a SVGA (800×600)**, que es el techo: el driver reserva los
  buffers con ese tamaño y desde la web sólo se puede **bajar**, nunca subir.
- **Se arranca en VGA (640×480)**, que es el equilibrio por defecto.
- **JPEG directamente del sensor** (`PIXFORMAT_JPEG`): el ESP32-S3 no
  comprime nada. Este proyecto no analiza los píxeles, así que pedir RGB565
  y convertir después sería gastar CPU para nada.
- `CAM_XCLK_HZ` = 20 MHz. Si ves fotogramas rayados o rotos, bájalo a 16 o
  a 10 MHz: el XCLK es lo primero que hay que tocar con estos sensores.

Los **fps que enseña el panel están medidos**, contando los fotogramas que
salen de verdad por la red. No hay ninguna cifra teórica en la interfaz.

---

## 3. PCA9685 y suspensión

| Señal | GPIO |
|-------|------|
| SDA   | **21** |
| SCL   | **47** |

- Dirección I²C: **0x40** (de fábrica, sin puentear A0–A5). El arranque
  comprueba que el chip responde ahí antes de usarlo; si no responde, lo
  dice en el panel y **reintenta cada 5 segundos** sin reiniciar la placa.
- Frecuencia PWM: **50 Hz**.
- Canales: **0** delantera izquierda, **1** delantera derecha,
  **2** trasera izquierda, **3** trasera derecha.

### 3.1 Alimentación de los servos — importante

Los cuatro SG90 **no se alimentan del ESP32-S3**. Van al conector V+ del
PCA9685 con una fuente de 5 V aparte (2 A o más si los cuatro se mueven a
la vez). Masa común entre esa fuente, el PCA9685 y el ESP32-S3.

### 3.2 Calibración

Los valores de fábrica en `car_config.h` son **conservadores a propósito**:

```c
#define SUSP_CAL_FL     { 1000, 1500, 2000, 0 }   // {min_us, centro_us, max_us, invertido}
```

1000–2000 µs son unos ±45°. Un SG90 admite típicamente 500–2400 µs, **pero
ése es el límite del servo, no el de tu chasis**. Abre el recorrido de 100
en 100 µs comprobando que el brazo de la suspensión no hace tope: un servo
empujando contra un tope mecánico se quema.

El firmware tiene además topes duros (`SUSP_US_HARD_MIN` / `MAX`) que
ninguna calibración puede saltarse, y la conversión está comprobada con
pruebas automáticas (`tools/host_tests/car/`).

Si una rueda sube cuando las demás bajan, pon su cuarto campo a `1`
(invertido) en vez de tocar los microsegundos.

---

## 4. L298N y motores

| Función | GPIO | Notas |
|---------|------|-------|
| ENA (PWM canal izquierdo) | **1**  | |
| IN1 (sentido izquierdo)   | **2**  | |
| IN2 (sentido izquierdo)   | **42** | |
| IN3 (sentido derecho)     | **41** | |
| IN4 (sentido derecho)     | **40** | |
| ENB (PWM canal derecho)   | **43** | = U0TXD, ver sección 5 |

- Canal A = los **dos motores del lado izquierdo** en paralelo.
- Canal B = los **dos motores del lado derecho** en paralelo.
- **Quita los jumpers ENA y ENB del módulo**: aquí el PWM va por esos pines.
- PWM a **20 kHz con 8 bits** (0–255), fuera del rango audible. El slider
  del panel es exactamente el duty: 0–255, sin conversiones por el medio.

### 4.1 ⚠ Resistencias de pull-down

Pon **10 kΩ a GND en las seis entradas** (ENA, ENB, IN1–IN4). Durante el
reset los GPIO del ESP32-S3 quedan en alta impedancia, y sin pull-down una
entrada flotando puede hacer arrancar un motor sola.

El firmware pone los seis pines a nivel bajo en la **primera línea** de
`setup()`, antes del Wi-Fi y de la cámara, pero eso no cubre el tiempo que
va desde que se suelta el reset hasta que arranca el programa. Las
resistencias sí.

### 4.2 Alimentación

El L298N con su fuente (7–12 V para motores típicos de carrito) y **masa
común** con el ESP32-S3. No alimentes el ESP32-S3 desde el regulador de 5 V
del L298N si los motores tiran fuerte: cuando arrancan, la tensión cae y la
placa se reinicia.

---

## 5. ⚠ GPIO 43 es U0TXD

`ENB` está en GPIO 43, que es el **TX del puerto serie 0**. Dos consecuencias:

1. **La consola tiene que salir por el USB nativo.** Es lo que hace
   `-DARDUINO_USB_CDC_ON_BOOT=1` en `platformio.ini`; en el IDE de Arduino
   es **Tools → USB CDC On Boot → Enabled**. Si no, el puerto serie y el PWM
   del canal derecho se pelean por el pin.

2. **El cargador de arranque en ROM escribe su log en ese pin** durante unos
   milisegundos en cada reset, antes de que exista tu programa. Con el
   L298N conectado, eso son pulsos en ENB: el motor derecho puede dar un
   tirón corto al encender.

   Esto **no se puede arreglar desde el firmware** — pasa antes de que haya
   firmware. Opciones: dejar el carrito con las ruedas en el aire al
   encender, alimentar la etapa de potencia con un interruptor aparte que se
   cierre después, o desactivar el log de arranque del ROM con el eFuse
   correspondiente (irreversible; sólo si sabes lo que haces).

Se menciona aquí porque es una consecuencia real del mapa de pines pedido,
no un defecto del código.

---

## 6. Freno activo: por qué viene desactivado

La hoja de datos del **L298 de ST** describe la parada rápida (*fast motor
stop*) con la entrada de habilitación en alto e **IN1 = IN2**, lo que
cortocircuita el motor contra sí mismo y lo frena.

Eso es lo que dice el chip. Lo que **no** se puede afirmar sin medirlo:

- Cómo se comporta **tu** módulo concreto (los clones llevan diodos y
  disipadores distintos).
- Qué corriente devuelve la frenada con **dos motores en paralelo por canal**.
- Si tus motores, al frenar desde la velocidad máxima, meten por el puente
  más corriente de la que aguanta.

Por eso el firmware frena **bajando el PWM en rampa**, que funciona siempre
y no puede dañar nada. Si has comprobado tu módulo y quieres freno activo:

```ini
build_flags = -DL298N_ALLOW_ACTIVE_BRAKE=1
```

Se mantiene sólo `DRIVE_BRAKE_HOLD_MS` (400 ms por defecto) y luego suelta:
dejar el puente cortocircuitando el motor indefinidamente sólo lo calienta.

**El modo "Fricción simulada" no reproduce el rozamiento real del terreno.**
Es una rampa de PWM configurable y en la interfaz se explica así.

---

## 7. Antes de encender — lista de comprobación

1. ¿Los seis pull-down de 10 kΩ del L298N están puestos?
2. ¿Quitados los jumpers ENA/ENB del L298N?
3. ¿Masa común entre ESP32-S3, L298N y la fuente de los servos?
4. ¿Los servos alimentados desde V+ del PCA9685, **no** desde el ESP32-S3?
5. ¿USB CDC On Boot activado?
6. ¿`AP_PASSWORD` cambiada? Con menos de 8 caracteres el firmware **no
   levanta el AP** y lo dice por consola, en vez de dejar la red abierta.
7. **Primer arranque con las ruedas en el aire.**

Luego: conecta el móvil a la red `ESP32_Car_RC` y abre `http://192.168.4.1`.

---

## 8. Lo que todavía hay que comprobar en la placa

Nada de lo que sigue se ha podido verificar desde el entorno de desarrollo,
porque no hay acceso al hardware:

- Que el mapa de pines de la cámara es el de tu módulo.
- Los fps reales del stream (el panel los mide, pero nadie los ha visto).
- Que 20 kHz de PWM va bien con tus motores concretos.
- El recorrido mecánico real de la suspensión, y si hay que ampliar o
  recortar la calibración de cada servo.
- El valor real del oscilador del PCA9685 (`PCA9685_OSC_HZ`): si mides la
  salida y no da 50 Hz exactos, corrígelo con
  `nuevo = actual × (50 / frecuencia_medida)`.
- El tirón de arranque del ENB descrito en la sección 5.
- Si `DRIVE_MIN_DUTY` (45) es el mínimo con el que tus motores empiezan a
  girar de verdad.
