#include "ultrasonic.h"

/* ---------------------------------------------------------------- datos --*/
struct UsChannel {
  uint8_t  trigPin;
  uint8_t  echoPin;

  /* escritos desde la ISR */
  volatile uint32_t riseUs;
  volatile uint32_t widthUs;
  volatile bool     newSample;

  /* filtro */
  float    ring[3];
  uint8_t  ringCount;
  uint8_t  ringIdx;
  float    filtered;
  float    lastRaw;
  uint32_t lastValidMs;
};

static UsChannel s_front = { US_FRONT_TRIG_PIN, US_FRONT_ECHO_PIN,
                             0, 0, false, {0,0,0}, 0, 0, NAN, NAN, 0 };
static UsChannel s_rear  = { US_REAR_TRIG_PIN,  US_REAR_ECHO_PIN,
                             0, 0, false, {0,0,0}, 0, 0, NAN, NAN, 0 };

/* --------------------------------------------------- planificador ------ */
enum UsPhase : uint8_t {
  PH_TRIG_FRONT = 0,
  PH_WAIT_FRONT,
  PH_GAP_FRONT,
  PH_TRIG_REAR,
  PH_WAIT_REAR,
  PH_GAP_REAR
};

static UsPhase   s_phase      = PH_TRIG_FRONT;
static uint32_t  s_phaseMs    = 0;
static uint32_t  s_pingStartUs= 0;
static uint32_t  s_cycles     = 0;

/* ------------------------------------------------------------------ ISR --*/
static void IRAM_ATTR isrFront() {
  uint32_t now = micros();
  if (digitalRead(US_FRONT_ECHO_PIN)) {
    s_front.riseUs = now;
  } else if (s_front.riseUs) {
    s_front.widthUs   = now - s_front.riseUs;
    s_front.riseUs    = 0;
    s_front.newSample = true;
  }
}

static void IRAM_ATTR isrRear() {
  uint32_t now = micros();
  if (digitalRead(US_REAR_ECHO_PIN)) {
    s_rear.riseUs = now;
  } else if (s_rear.riseUs) {
    s_rear.widthUs   = now - s_rear.riseUs;
    s_rear.riseUs    = 0;
    s_rear.newSample = true;
  }
}

/* --------------------------------------------------------------- filtro --*/
static float median3(float a, float b, float c) {
  if (a > b) { float t = a; a = b; b = t; }
  if (b > c) { float t = b; b = c; c = t; }
  if (a > b) { float t = a; a = b; b = t; }
  return b;
}

static void pushSample(UsChannel &ch, float cm) {
  ch.lastRaw = cm;
  ch.ring[ch.ringIdx] = cm;
  ch.ringIdx = (ch.ringIdx + 1) % 3;
  if (ch.ringCount < 3) ch.ringCount++;

  float value;
  if (ch.ringCount < 3) {
    value = cm;                                  /* aun sin mediana */
  } else {
    value = median3(ch.ring[0], ch.ring[1], ch.ring[2]);
  }

  /* Suavizado exponencial ligero: quita ruido sin retrasar la reaccion. */
  if (isnan(ch.filtered)) ch.filtered = value;
  else ch.filtered = US_EMA_ALPHA * value + (1.0f - US_EMA_ALPHA) * ch.filtered;

  ch.lastValidMs = millis();
}

/* Devuelve true si el canal produjo una muestra valida. */
static bool collect(UsChannel &ch) {
  if (!ch.newSample) return false;

  noInterrupts();
  uint32_t w = ch.widthUs;
  ch.newSample = false;
  interrupts();

  float cm = w / 58.0f;

  /* Descarta timeouts y valores fisicamente imposibles. */
  if (w == 0 || w >= US_TIMEOUT_US) return false;
  if (cm < US_MIN_VALID_CM || cm > US_MAX_VALID_CM) return false;

  pushSample(ch, cm);
  return true;
}

static void fireTrigger(UsChannel &ch) {
  ch.newSample = false;
  ch.riseUs    = 0;
  digitalWrite(ch.trigPin, LOW);
  delayMicroseconds(3);
  digitalWrite(ch.trigPin, HIGH);
  delayMicroseconds(10);          /* 10 us: el pulso que exige el HC-SR04 */
  digitalWrite(ch.trigPin, LOW);
  s_pingStartUs = micros();
}

/* ----------------------------------------------------------------- API ---*/
void ultraInit() {
  pinMode(s_front.trigPin, OUTPUT);
  pinMode(s_rear.trigPin,  OUTPUT);
  digitalWrite(s_front.trigPin, LOW);
  digitalWrite(s_rear.trigPin,  LOW);

  pinMode(s_front.echoPin, INPUT);
  pinMode(s_rear.echoPin,  INPUT);

  attachInterrupt(digitalPinToInterrupt(s_front.echoPin), isrFront, CHANGE);
  attachInterrupt(digitalPinToInterrupt(s_rear.echoPin),  isrRear,  CHANGE);

  s_phase   = PH_TRIG_FRONT;
  s_phaseMs = millis();
  LOGI("HC-SR04 listos (frente trig=%d echo=%d / atras trig=%d echo=%d)",
       s_front.trigPin, s_front.echoPin, s_rear.trigPin, s_rear.echoPin);
}

void ultraService() {
  uint32_t now = millis();

  switch (s_phase) {

    case PH_TRIG_FRONT:
      fireTrigger(s_front);
      s_phase   = PH_WAIT_FRONT;
      s_phaseMs = now;
      break;

    case PH_WAIT_FRONT:
      if (collect(s_front)) {
        s_phase = PH_GAP_FRONT; s_phaseMs = now;
      } else if (micros() - s_pingStartUs > US_TIMEOUT_US) {
        /* Sin eco: fuera de rango o sensor ausente. No bloqueamos nada. */
        s_phase = PH_GAP_FRONT; s_phaseMs = now;
      }
      break;

    case PH_GAP_FRONT:
      /* Separacion obligatoria: el eco del delantero debe extinguirse
       * antes de tocar el trasero. Asi nunca se solapan. */
      if (now - s_phaseMs >= US_INTER_PING_MS) {
        s_phase = PH_TRIG_REAR; s_phaseMs = now;
      }
      break;

    case PH_TRIG_REAR:
      fireTrigger(s_rear);
      s_phase   = PH_WAIT_REAR;
      s_phaseMs = now;
      break;

    case PH_WAIT_REAR:
      if (collect(s_rear)) {
        s_phase = PH_GAP_REAR; s_phaseMs = now;
      } else if (micros() - s_pingStartUs > US_TIMEOUT_US) {
        s_phase = PH_GAP_REAR; s_phaseMs = now;
      }
      break;

    case PH_GAP_REAR:
      if (now - s_phaseMs >= US_CYCLE_GAP_MS) {
        s_cycles++;
        s_phase = PH_TRIG_FRONT; s_phaseMs = now;
      }
      break;
  }
}

static float readFiltered(const UsChannel &ch) {
  if (millis() - ch.lastValidMs > US_STALE_MS) return NAN;
  return ch.filtered;
}

float ultraFront() { return readFiltered(s_front); }
float ultraRear()  { return readFiltered(s_rear);  }

bool ultraFrontHealthy() { return (millis() - s_front.lastValidMs) <= US_STALE_MS; }
bool ultraRearHealthy()  { return (millis() - s_rear.lastValidMs)  <= US_STALE_MS; }

float ultraFrontRaw() { return s_front.lastRaw; }

void ultraResetFrontFilter() {
  s_front.ringCount = 0;
  s_front.ringIdx   = 0;
  s_front.filtered  = NAN;
}

uint32_t ultraCycles() { return s_cycles; }
