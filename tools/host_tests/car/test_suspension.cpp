/**
 * test_suspension.cpp - Pruebas de las matematicas de la suspension.
 *
 * Compila suspension_map.cpp DE VERDAD. Lo que se comprueba aqui es
 * justamente lo que puede romper un servo si esta mal: que ninguna entrada
 * (por rara que sea) saque el pulso fuera del recorrido calibrado.
 */
#include "../../../robot_car_s3/suspension_map.h"
#include <stdio.h>

static int g_fail = 0, g_run = 0;
static void check(bool cond, const char *what) {
  g_run++;
  if (!cond) { g_fail++; printf("   FALLO: %s\n", what); }
}

int main() {
  printf("== Suspension: calibracion, recorrido y cuentas del PCA9685 ==\n");

  const ServoCal base = {1000, 1500, 2000, 0};

  /* ---- 1. saneado de la calibracion --------------------------------- */
  {
    ServoCal c = suspSanitizeCal(base, 700, 2300);
    check(c.minUs == 1000 && c.centerUs == 1500 && c.maxUs == 2000,
          "una calibracion correcta no se toca");

    ServoCal bad = {2000, 1500, 1000, 0};          /* min y max al reves */
    c = suspSanitizeCal(bad, 700, 2300);
    check(c.minUs < c.maxUs, "min y max invertidos se ordenan");

    ServoCal wild = {100, 50, 9000, 1};            /* fuera de los topes */
    c = suspSanitizeCal(wild, 700, 2300);
    check(c.minUs >= 700 && c.maxUs <= 2300, "los topes duros se respetan");
    check(c.centerUs >= c.minUs && c.centerUs <= c.maxUs,
          "el centro queda dentro del recorrido");
  }

  /* ---- 2. puntos clave del recorrido -------------------------------- */
  {
    const ServoCal c = suspSanitizeCal(base, 700, 2300);
    check(suspUsFromPct(c, 0.0f)   == 1000, "0 % = posicion minima");
    check(suspUsFromPct(c, 50.0f)  == 1500, "50 % = centro calibrado");
    check(suspUsFromPct(c, 100.0f) == 2000, "100 % = posicion maxima");
    check(suspUsFromPct(c, 25.0f)  == 1250, "el tramo bajo interpola bien");
    check(suspUsFromPct(c, 75.0f)  == 1750, "el tramo alto interpola bien");
  }

  /* ---- 3. centro descentrado ---------------------------------------- */
  {
    /* Geometria asimetrica: el reposo no esta en el medio. */
    const ServoCal c = suspSanitizeCal({1000, 1200, 2000, 0}, 700, 2300);
    check(suspUsFromPct(c, 50.0f) == 1200, "un centro descentrado se respeta");
    check(suspUsFromPct(c, 25.0f) == 1100, "y no deforma el tramo bajo");
    check(suspUsFromPct(c, 75.0f) == 1600, "ni el tramo alto");
  }

  /* ---- 4. recorte de entradas absurdas ------------------------------- */
  {
    const ServoCal c = suspSanitizeCal(base, 700, 2300);
    check(suspUsFromPct(c, -500.0f) == 1000, "un porcentaje negativo se recorta");
    check(suspUsFromPct(c, 900.0f)  == 2000, "un porcentaje enorme se recorta");
    check(suspClampPct(-1.0f) == 0.0f && suspClampPct(300.0f) == 100.0f,
          "suspClampPct recorta a 0..100");
  }

  /* ---- 5. barrido completo: nunca fuera del recorrido ---------------- */
  {
    const ServoCal c = suspSanitizeCal(base, 700, 2300);
    bool inside = true, monotonic = true;
    uint16_t prev = 0;
    for (int i = -50; i <= 150; i++) {
      const uint16_t us = suspUsFromPct(c, (float)i);
      if (us < c.minUs || us > c.maxUs) inside = false;
      if (us < prev) monotonic = false;
      prev = us;
    }
    check(inside,    "en todo el barrido el pulso se queda dentro de min..max");
    check(monotonic, "subir el porcentaje nunca baja el pulso");
  }

  /* ---- 6. servo invertido -------------------------------------------- */
  {
    const ServoCal c = suspSanitizeCal({1000, 1500, 2000, 1}, 700, 2300);
    check(suspUsFromPct(c, 0.0f)   == 2000, "invertido: 0 % va al otro extremo");
    check(suspUsFromPct(c, 100.0f) == 1000, "invertido: 100 % va al contrario");
    check(suspUsFromPct(c, 50.0f)  == 1500, "invertido: el centro sigue siendo el centro");
  }

  /* ---- 7. cuentas del PCA9685 ---------------------------------------- */
  {
    /* 4096 pasos por periodo; a 50 Hz el periodo son 20000 us.
     * 1500 us -> 1500 * 4096 / 20000 = 307,2 -> 307. */
    check(suspTicksFromUs(1500, 50) == 307, "1500 us a 50 Hz son 307 cuentas");
    check(suspTicksFromUs(1000, 50) == 204, "1000 us a 50 Hz son 204 cuentas");
    check(suspTicksFromUs(2000, 50) == 409, "2000 us a 50 Hz son 409 cuentas");
    check(suspTicksFromUs(0, 50)    == 0,   "0 us son 0 cuentas");
    check(suspTicksFromUs(60000, 50) <= 4095, "nunca se pasa de 4095 cuentas");
    check(suspTicksFromUs(1500, 0)  == 0,   "frecuencia 0 no divide por cero");

    bool mono = true;
    uint16_t prev = 0;
    for (uint16_t us = 700; us <= 2300; us++) {
      const uint16_t tk = suspTicksFromUs(us, 50);
      if (tk < prev) mono = false;
      prev = tk;
    }
    check(mono, "mas microsegundos, nunca menos cuentas");
  }

  /* ---- 8. rampa de los servos ----------------------------------------- */
  {
    float pos = 0.0f;
    /* 60 %/s durante 20 ms = 1,2 % por paso. */
    pos = suspSlew(pos, 100.0f, 60.0f, 20);
    check(pos > 1.0f && pos < 1.5f, "la rampa avanza lo que toca, no de golpe");

    pos = 99.0f;
    pos = suspSlew(pos, 100.0f, 60.0f, 1000);
    check(pos == 100.0f, "la rampa no se pasa de la consigna al subir");

    pos = 1.0f;
    pos = suspSlew(pos, 0.0f, 60.0f, 1000);
    check(pos == 0.0f, "la rampa no se pasa de la consigna al bajar");

    pos = 50.0f;
    check(suspSlew(pos, 50.0f, 60.0f, 20) == 50.0f, "si ya esta, no se mueve");
    check(suspSlew(pos, 90.0f, 60.0f, 0)  == 50.0f, "sin tiempo no hay movimiento");
    check(suspSlew(pos, 90.0f, 0.0f, 20)  == 50.0f, "a velocidad 0 no hay movimiento");

    /* Recorrido completo: llega y no oscila. */
    pos = 0.0f;
    for (int i = 0; i < 200; i++) pos = suspSlew(pos, 100.0f, 60.0f, 20);
    check(pos == 100.0f, "la rampa acaba llegando a la consigna");
  }

  printf("   %d comprobaciones, %d fallos\n", g_run, g_fail);
  return g_fail ? 1 : 0;
}
