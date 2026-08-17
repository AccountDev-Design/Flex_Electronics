#include "messages.h"
#include "oled_face.h"

/* ==========================================================================
 * Bancos de frases.
 *
 * Cada evento tiene varias formas de decirse. El motor elige una distinta
 * cada vez y, en algunos casos, pega dos fragmentos para que la frase no
 * suene siempre igual.
 * ========================================================================*/

static const char *const OBSTACLE_OPEN[] = {
  "Uy, hay algo delante.",
  "Parece que encontré una pared.",
  "Este camino está bloqueado.",
  "No puedo continuar por aquí.",
  "Tengo algo demasiado cerca.",
  "Hmm... aquí no sigo."
};
static const char *const OBSTACLE_CONT[] = {
  "Buscaré otra salida.",
  "Voy a comprobar atrás.",
  "Déjame pensar un momento.",
  "Trataré de rodearlo.",
  "Esto me impide avanzar."
};

static const char *const SEARCHING[] = {
  "Voy a mirar alrededor.",
  "Déjame buscar otro camino.",
  "Creo que puedo rodearlo.",
  "Voy a comprobar los lados.",
  "Un momento, buscaré espacio."
};

static const char *const EXIT_FOUND[] = {
  "Perfecto, encontré espacio.",
  "Ya puedo continuar.",
  "Encontré otro camino.",
  "Listo, por aquí paso.",
  "Eso estuvo cerca."
};

static const char *const REAR_BLOCKED[] = {
  "Atrás tampoco hay sitio.",
  "No puedo retroceder.",
  "Estoy entre dos paredes.",
  "Detrás está ocupado."
};

static const char *const STUCK[] = {
  "Creo que estoy atrapado.",
  "Esto se complica.",
  "Voy a probar otra cosa.",
  "No me rindo, insistiré.",
  "Vaya lío... a ver por aquí."
};

static const char *const PERSON_FAR[] = {
  "Hola, veo a alguien.",
  "Parece que hay una persona.",
  "Hola por ahí.",
  "Detecté a una persona."
};
static const char *const PERSON_NEAR[] = {
  "Estás muy cerca, freno.",
  "Cuidado, te tengo delante.",
  "Mejor me paro un momento.",
  "Prefiero no acercarme más."
};

/* Plantillas: el %s se sustituye por el objeto real que vio la camara. */
static const char *const OBJECT_FAR[] = {
  "Creo que eso es %s.",
  "Veo %s.",
  "Parece haber %s delante.",
  "Ahí hay %s."
};
static const char *const OBJECT_NEAR[] = {
  "Hay %s muy cerca.",
  "Tengo %s justo delante.",
  "Casi choco con %s.",
  "%s me corta el paso."
};

static const char *const TEMP_TPL[] = {
  "Hay %d °C.",
  "Estamos a %d grados.",
  "El termómetro marca %d °C."
};
static const char *const HUM_TPL[] = {
  "La humedad es %d%%.",
  "Hay un %d%% de humedad.",
  "Marco %d%% de humedad."
};

static const char *const COLOR_TPL[] = {
  "Veo algo %s.",
  "Parece %s.",
  "Eso se ve %s.",
  "Diría que es %s."
};
static const char *const COLOR_UNSURE[] = {
  "No estoy muy seguro del color.",
  "No distingo bien ese color.",
  "Ese color no lo tengo claro."
};

static const char *const SCAN_LEFT_MSG[] = {
  "La izquierda parece más libre.",
  "Hay más espacio a la izquierda.",
  "Me iré por la izquierda."
};
static const char *const SCAN_RIGHT_MSG[] = {
  "La derecha parece más libre.",
  "Hay más espacio a la derecha.",
  "Me iré por la derecha."
};
static const char *const SCAN_EQUAL_MSG[] = {
  "Los dos lados están igual.",
  "No veo diferencia; probaré uno.",
  "Da igual por dónde: elijo yo."
};

static const char *const MODE_AUTO_MSG[] = {
  "Modo autónomo activado.",
  "Voy solo a partir de ahora.",
  "Autonomía en marcha."
};
static const char *const MODE_MANUAL_MSG[] = {
  "Modo manual.",
  "Tú mandas ahora.",
  "Control manual activado."
};

static const char *const IDLE_CHAT[] = {
  "Todo tranquilo por aquí.",
  "Esperando órdenes.",
  "¿Vamos a algún sitio?",
  "Aquí sigo, atento."
};

/* ==========================================================================
 * Estado del motor de frases
 * ========================================================================*/
static uint8_t          s_lastVariant[CAT_COUNT];
static uint32_t         s_lastEmitMs[CAT_COUNT];
static ExternalPhraseFn s_external = nullptr;

void messagesInit() {
  for (uint8_t i = 0; i < CAT_COUNT; i++) {
    s_lastVariant[i] = 0xFF;
    s_lastEmitMs[i]  = 0;
  }
  randomSeed(esp_random());
}

void messagesSetExternalProvider(ExternalPhraseFn fn) { s_external = fn; }

uint8_t messagesPickVariant(MsgCategory cat, uint8_t n) {
  if (n <= 1) return 0;
  uint8_t v;
  /* Nunca la misma variante dos veces seguidas. */
  for (uint8_t t = 0; t < 6; t++) {
    v = (uint8_t)random(n);
    if (v != s_lastVariant[cat]) break;
  }
  s_lastVariant[cat] = v;
  return v;
}

static bool cooldownOk(MsgCategory cat, bool forced) {
  if (forced) return true;
  uint32_t now = millis();
  if (s_lastEmitMs[cat] && (now - s_lastEmitMs[cat]) < PHRASE_COOLDOWN_MS)
    return false;
  return true;
}

static bool say(MsgCategory cat, const char *text,
                MsgPriority prio, FaceMood mood) {
  s_lastEmitMs[cat] = millis();
  return faceSay(text, prio, mood);
}

/* Prioridad y expresion que le corresponden a cada categoria. */
static MsgPriority prioOf(MsgCategory cat) {
  switch (cat) {
    case CAT_OBSTACLE:     return PRIO_OBSTACLE;
    case CAT_REAR_BLOCKED: return PRIO_OBSTACLE;
    case CAT_STUCK:        return PRIO_OBSTACLE;
    case CAT_SEARCHING:    return PRIO_MANEUVER;
    case CAT_EXIT_FOUND:   return PRIO_MANEUVER;
    case CAT_PERSON:       return PRIO_TALK;
    case CAT_OBJECT:       return PRIO_TALK;
    case CAT_TEMPERATURE:
    case CAT_HUMIDITY:
    case CAT_COLOR:        return PRIO_SENSOR;
    case CAT_MODE:         return PRIO_INFO;
    default:               return PRIO_IDLE;
  }
}

static FaceMood moodOf(MsgCategory cat) {
  switch (cat) {
    case CAT_OBSTACLE:     return FACE_SURPRISE;
    case CAT_REAR_BLOCKED: return FACE_WORRIED;
    case CAT_STUCK:        return FACE_BLOCKED;
    case CAT_SEARCHING:    return FACE_THINKING;
    case CAT_EXIT_FOUND:   return FACE_HAPPY;
    case CAT_PERSON:       return FACE_HAPPY;
    case CAT_OBJECT:       return FACE_CURIOUS;
    case CAT_COLOR:        return FACE_CURIOUS;
    default:               return FACE_NORMAL;
  }
}

/* ==========================================================================
 * Emision
 * ========================================================================*/
static bool emitFrom(MsgCategory cat, const char *const *bank, uint8_t n,
                     bool forced) {
  if (!cooldownOk(cat, forced)) return false;

  char buf[96];

  /* Si hay una IA externa registrada se le da la primera oportunidad;
   * si no contesta, seguimos con el sistema local de siempre. */
  if (s_external && s_external(cat, nullptr, buf, sizeof(buf))) {
    return say(cat, buf, prioOf(cat), moodOf(cat));
  }

  uint8_t v = messagesPickVariant(cat, n);
  return say(cat, bank[v], prioOf(cat), moodOf(cat));
}

bool messagesEmit(MsgCategory cat) {
  switch (cat) {
    case CAT_OBSTACLE: {
      if (!cooldownOk(cat, false)) return false;
      char buf[110];
      uint8_t a = messagesPickVariant(CAT_OBSTACLE,
                                      sizeof(OBSTACLE_OPEN) / sizeof(char *));
      /* Mensaje compuesto: la mayoria de las veces se pega una segunda
       * parte, asi el mismo evento nunca suena identico. */
      if (random(100) < 60) {
        uint8_t b = (uint8_t)random(sizeof(OBSTACLE_CONT) / sizeof(char *));
        snprintf(buf, sizeof(buf), "%s %s", OBSTACLE_OPEN[a], OBSTACLE_CONT[b]);
      } else {
        snprintf(buf, sizeof(buf), "%s", OBSTACLE_OPEN[a]);
      }
      return say(CAT_OBSTACLE, buf, PRIO_OBSTACLE, FACE_SURPRISE);
    }
    case CAT_SEARCHING:
      return emitFrom(cat, SEARCHING, sizeof(SEARCHING) / sizeof(char *), false);
    case CAT_EXIT_FOUND:
      return emitFrom(cat, EXIT_FOUND, sizeof(EXIT_FOUND) / sizeof(char *), false);
    case CAT_REAR_BLOCKED:
      return emitFrom(cat, REAR_BLOCKED, sizeof(REAR_BLOCKED) / sizeof(char *), false);
    case CAT_STUCK:
      return emitFrom(cat, STUCK, sizeof(STUCK) / sizeof(char *), false);
    case CAT_IDLE_CHAT:
      return emitFrom(cat, IDLE_CHAT, sizeof(IDLE_CHAT) / sizeof(char *), false);
    default:
      return false;
  }
}

bool messagesEmitForced(MsgCategory cat) {
  s_lastEmitMs[cat] = 0;
  return messagesEmit(cat);
}

/* ------------------------------------------------------------- objetos ---*/
const char *objectNounEs(const char *label) {
  if (!label)                        return "algo";
  if (!strcmp(label, "person"))      return "una persona";
  if (!strcmp(label, "bottle"))      return "una botella";
  if (!strcmp(label, "chair"))       return "una silla";
  if (!strcmp(label, "obstacle"))    return "un obstáculo";
  if (!strcmp(label, "moving"))      return "algo que se mueve";
  if (!strcmp(label, "object"))      return "un objeto";
  return "algo";
}

/**
 * Fusion camara + ultrasonido.
 *
 * Ver una persona a 2 metros no es lo mismo que tenerla a 40 cm: la camara
 * aporta el "que" y el ultrasonido el "como de urgente".
 */
bool messagesObjectSeen(const char *label, float confidence, float distFrontCm) {
  if (!label || !strcmp(label, "none")) return false;

  bool  isPerson = (strcmp(label, "person") == 0);
  bool  near     = !isnan(distFrontCm) &&
                   distFrontCm < (isPerson ? FUSION_PERSON_NEAR_CM
                                           : FUSION_OBJECT_NEAR_CM);
  MsgCategory cat = isPerson ? CAT_PERSON : CAT_OBJECT;
  if (!cooldownOk(cat, false)) return false;

  char buf[110];

  if (isPerson) {
    const char *const *bank = near ? PERSON_NEAR : PERSON_FAR;
    uint8_t n = near ? (uint8_t)(sizeof(PERSON_NEAR) / sizeof(char *))
                     : (uint8_t)(sizeof(PERSON_FAR)  / sizeof(char *));
    uint8_t v = messagesPickVariant(cat, n);
    snprintf(buf, sizeof(buf), "%s", bank[v]);
  } else {
    const char *const *bank = near ? OBJECT_NEAR : OBJECT_FAR;
    uint8_t n = near ? (uint8_t)(sizeof(OBJECT_NEAR) / sizeof(char *))
                     : (uint8_t)(sizeof(OBJECT_FAR)  / sizeof(char *));
    uint8_t v = messagesPickVariant(cat, n);
    snprintf(buf, sizeof(buf), bank[v], objectNounEs(label));
  }

  /* Si ademas esta muy cerca, se anade la intencion. */
  if (near && random(100) < 55) {
    strncat(buf, " Tendré que rodearlo.", sizeof(buf) - strlen(buf) - 1);
  }

  (void)confidence;
  return say(cat, buf, near ? PRIO_MANEUVER : PRIO_TALK,
             near ? FACE_WORRIED : (isPerson ? FACE_HAPPY : FACE_CURIOUS));
}

/* -------------------------------------------------------------- color ----*/
bool messagesColorReport(ColorName c, float confidence) {
  if (!cooldownOk(CAT_COLOR, true)) return false;   /* siempre a peticion */
  char buf[96];

  if (c == COL_UNKNOWN || confidence < 0.35f) {
    uint8_t v = messagesPickVariant(CAT_COLOR,
                                    sizeof(COLOR_UNSURE) / sizeof(char *));
    snprintf(buf, sizeof(buf), "%s", COLOR_UNSURE[v]);
  } else {
    uint8_t v = messagesPickVariant(CAT_COLOR,
                                    sizeof(COLOR_TPL) / sizeof(char *));
    snprintf(buf, sizeof(buf), COLOR_TPL[v], colorNameEs(c));
  }
  return say(CAT_COLOR, buf, PRIO_SENSOR, FACE_CURIOUS);
}

/* --------------------------------------------------------- temperatura ---*/
bool messagesTemperature(float tempC, bool valid) {
  char buf[110];
  if (!valid || isnan(tempC)) {
    return say(CAT_TEMPERATURE, "Ahora no puedo medir la temperatura.",
               PRIO_SENSOR, FACE_WORRIED);
  }
  uint8_t v = messagesPickVariant(CAT_TEMPERATURE,
                                  sizeof(TEMP_TPL) / sizeof(char *));
  snprintf(buf, sizeof(buf), TEMP_TPL[v], (int)lroundf(tempC));

  /* Comentario cualitativo: le da naturalidad sin alargar demasiado. */
  if (tempC >= 28.0f)      strncat(buf, " Está bastante cálido.", sizeof(buf) - strlen(buf) - 1);
  else if (tempC <= 17.0f) strncat(buf, " Hace algo de fresco.",  sizeof(buf) - strlen(buf) - 1);

  return say(CAT_TEMPERATURE, buf, PRIO_SENSOR, FACE_NORMAL);
}

bool messagesHumidity(float hum, bool valid) {
  char buf[110];
  if (!valid || isnan(hum)) {
    return say(CAT_HUMIDITY, "Ahora no puedo medir la humedad.",
               PRIO_SENSOR, FACE_WORRIED);
  }
  uint8_t v = messagesPickVariant(CAT_HUMIDITY,
                                  sizeof(HUM_TPL) / sizeof(char *));
  snprintf(buf, sizeof(buf), HUM_TPL[v], (int)lroundf(hum));

  if (hum >= 70.0f)      strncat(buf, " El aire está húmedo.", sizeof(buf) - strlen(buf) - 1);
  else if (hum <= 30.0f) strncat(buf, " El ambiente está seco.", sizeof(buf) - strlen(buf) - 1);

  return say(CAT_HUMIDITY, buf, PRIO_SENSOR, FACE_NORMAL);
}

/* ------------------------------------------------------------- barrido ---*/
bool messagesScanDecision(int8_t dir, float leftCm, float rightCm) {
  (void)leftCm; (void)rightCm;
  const char *const *bank;
  uint8_t n;
  if (dir < 0)      { bank = SCAN_LEFT_MSG;  n = sizeof(SCAN_LEFT_MSG)  / sizeof(char *); }
  else if (dir > 0) { bank = SCAN_RIGHT_MSG; n = sizeof(SCAN_RIGHT_MSG) / sizeof(char *); }
  else              { bank = SCAN_EQUAL_MSG; n = sizeof(SCAN_EQUAL_MSG) / sizeof(char *); }

  uint8_t v = messagesPickVariant(CAT_SEARCHING, n);
  return say(CAT_SEARCHING, bank[v], PRIO_MANEUVER, FACE_THINKING);
}

/* --------------------------------------------------------------- modo ----*/
bool messagesMode(bool autonomous) {
  const char *const *bank = autonomous ? MODE_AUTO_MSG : MODE_MANUAL_MSG;
  uint8_t n = autonomous ? (uint8_t)(sizeof(MODE_AUTO_MSG)   / sizeof(char *))
                         : (uint8_t)(sizeof(MODE_MANUAL_MSG) / sizeof(char *));
  uint8_t v = messagesPickVariant(CAT_MODE, n);
  return say(CAT_MODE, bank[v], PRIO_INFO, FACE_NORMAL);
}

bool messagesIdleChat() {
  return emitFrom(CAT_IDLE_CHAT, IDLE_CHAT,
                  sizeof(IDLE_CHAT) / sizeof(char *), false);
}

/* ------------------------------------------------------------ criticos ---*/
bool messagesCritical(const char *text) {
  /* Maxima prioridad: interrumpe cualquier cosa que hubiera en pantalla. */
  return faceSay(text, PRIO_CRITICAL, FACE_BLOCKED);
}
