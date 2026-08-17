#include "environment_sensor.h"

#define DHT_MAX_EDGES   90
#define DHT_START_LOW_MS 20     /* el DHT11 pide >=18 ms */
#define DHT_CAPTURE_MS   12     /* 40 bits ~5 ms; 12 ms sobra de largo */

enum EnvPhase : uint8_t {
  EP_IDLE = 0,
  EP_PULL_LOW,
  EP_CAPTURE,
  EP_DECODE
};

static EnvPhase          s_phase   = EP_IDLE;
static uint32_t          s_phaseMs = 0;
static uint32_t          s_lastReadMs = 0;
static bool              s_requested  = false;

static volatile uint32_t s_edges[DHT_MAX_EDGES];
static volatile uint8_t  s_edgeCount = 0;

static float    s_tempC    = NAN;
static float    s_hum      = NAN;
static bool     s_valid    = false;
static uint8_t  s_failStreak = 0;

/* --------------------------------------------------------------- ISR ---- */
static void IRAM_ATTR dhtIsr() {
  if (s_edgeCount < DHT_MAX_EDGES) {
    s_edges[s_edgeCount++] = micros();
  }
}

/* ---------------------------------------------------------- decodifica -- */
/**
 * Reconstruye los 40 bits a partir de las marcas de tiempo.
 *
 * Cada bit son dos flancos: ~50 us en bajo y luego 26 us (cero) o 70 us
 * (uno) en alto. En vez de pelearse con el preambulo, se cogen los 80
 * ultimos intervalos, que son exactamente los 40 bits de datos.
 */
static bool decodeFrame(uint8_t out[5]) {
  uint8_t count = s_edgeCount;
  if (count < 82) return false;            /* respuesta incompleta */

  int nIntervals = (int)count - 1;
  int base = nIntervals - 80;
  if (base < 0) return false;

  memset(out, 0, 5);
  for (int i = 0; i < 40; i++) {
    uint32_t highUs = s_edges[base + 2 * i + 2] - s_edges[base + 2 * i + 1];
    /* umbral holgado entre los 26 us del cero y los 70 us del uno */
    if (highUs > 45) out[i / 8] |= (uint8_t)(0x80 >> (i % 8));
  }

  uint8_t sum = (uint8_t)(out[0] + out[1] + out[2] + out[3]);
  return sum == out[4];
}

/* --------------------------------------------------------------- API ---- */
void envInit() {
  pinMode(DHT11_PIN, INPUT_PULLUP);
  s_phase      = EP_IDLE;
  s_phaseMs    = millis();
  s_lastReadMs = millis() - DHT_PERIOD_MS;   /* primera lectura enseguida */
  LOGI("DHT11 en GPIO%d (lectura no bloqueante)", DHT11_PIN);
}

void envRequest() { s_requested = true; }

void envService() {
  uint32_t now = millis();

  switch (s_phase) {

    case EP_IDLE: {
      /* El DHT11 no admite lecturas mas rapidas que DHT_PERIOD_MS. */
      if ((now - s_lastReadMs) < DHT_PERIOD_MS) break;
      s_requested = false;

      /* Paso 1: bajar la linea y salir. Los 20 ms los cuenta millis(). */
      pinMode(DHT11_PIN, OUTPUT);
      digitalWrite(DHT11_PIN, LOW);
      s_phase   = EP_PULL_LOW;
      s_phaseMs = now;
      break;
    }

    case EP_PULL_LOW:
      if (now - s_phaseMs < DHT_START_LOW_MS) break;

      /* Paso 2: soltar la linea y armar la captura por interrupcion. */
      s_edgeCount = 0;
      pinMode(DHT11_PIN, INPUT_PULLUP);
      attachInterrupt(digitalPinToInterrupt(DHT11_PIN), dhtIsr, CHANGE);
      s_phase   = EP_CAPTURE;
      s_phaseMs = now;
      break;

    case EP_CAPTURE:
      if (now - s_phaseMs < DHT_CAPTURE_MS) break;
      detachInterrupt(digitalPinToInterrupt(DHT11_PIN));
      s_phase = EP_DECODE;
      break;

    case EP_DECODE: {
      uint8_t d[5];
      if (decodeFrame(d)) {
        /* DHT11: byte0 = humedad entera, byte2 = temperatura entera.
         * Los bytes decimales valen 0 en casi todos los modulos. */
        float h = d[0] + d[1] * 0.1f;
        float t = d[2] + (d[3] & 0x7F) * 0.1f;
        if (d[3] & 0x80) t = -t;

        /* Descarta lo que este fuera del rango fisico del DHT11. */
        if (h >= 0.0f && h <= 100.0f && t >= -20.0f && t <= 70.0f) {
          s_hum   = h;
          s_tempC = t;
          s_valid = true;
          s_failStreak = 0;
        } else if (s_failStreak < 255) {
          s_failStreak++;
        }
      } else if (s_failStreak < 255) {
        s_failStreak++;
      }

      s_lastReadMs = now;
      s_phase      = EP_IDLE;
      break;
    }
  }
}

float envTemperatureC() { return s_valid ? s_tempC : NAN; }
float envHumidity()     { return s_valid ? s_hum   : NAN; }
bool  envValid()        { return s_valid; }
bool  envHealthy()      { return s_failStreak < DHT_MAX_FAILS; }
