/**
 * test_drive.cpp - Pruebas de la logica de traccion en el PC.
 *
 * Compila drive_logic.cpp DE VERDAD (no una copia) y lo hace avanzar con
 * un reloj simulado, que es lo que permite comprobar de forma repetible
 * cosas que en la placa solo se ven con un osciloscopio y suerte:
 * rampas, paso por cero, failsafe y desbordamiento de millis().
 */
#include "../../../robot_car_s3/drive_logic.h"
#include <stdio.h>
#include <stdlib.h>

static int g_fail = 0, g_run = 0;

static void check(bool cond, const char *what) {
  g_run++;
  if (!cond) { g_fail++; printf("   FALLO: %s\n", what); }
}

static DriveTuning tuning() {
  DriveTuning t;
  t.maxDuty      = 255;
  t.minDuty      = 45;
  t.accelPerS    = 420;
  t.frictionPerS = 700;
  t.reversePerS  = 900;
  t.turnScalePct = 85;
  t.cmdTimeoutMs = 600;
  return t;
}

/** Avanza el reloj en pasos de 10 ms renovando (o no) la orden. */
static void run(DriveLogic &d, uint32_t &t, uint32_t ms, DriveCmd keep, bool renew) {
  for (uint32_t i = 0; i < ms; i += 10) {
    t += 10;
    if (renew) d.command(keep, t);
    d.update(t);
  }
}

int main() {
  printf("== Traccion: rampas, frenado, failsafe ==\n");

  /* ---- 1. arranque ------------------------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t);
    check(d.left() == 0 && d.right() == 0, "arranca con los motores parados");
    check(d.stopCause() == STOP_RELEASED,  "arranca en estado de parada normal");
    check(!d.emergency(),                  "arranca sin emergencia");

    /* Sin tope de velocidad, una orden de avanzar no puede mover nada. */
    d.command(DRIVE_FORWARD, t);
    run(d, t, 500, DRIVE_FORWARD, true);
    check(d.left() == 0 && d.right() == 0, "sin velocidad configurada no se mueve");
  }

  /* ---- 2. rampa de subida ------------------------------------------ */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_FORWARD, t);
    d.update(t + 10); t += 10;
    check(d.left() > 0 && d.left() < 200, "la salida arranca en rampa, no de golpe");
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 200 && d.right() == 200, "la rampa llega al tope pedido");
    check(d.left() <= 255,                     "nunca supera el maximo del PWM");
  }

  /* ---- 3. friccion simulada ---------------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.setBrakeMode(BRAKE_FRICTION);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);

    d.command(DRIVE_STOP, t);
    d.update(t + 10); t += 10;
    const int first = d.left();
    check(first > 0 && first < 200, "al soltar baja, pero no se planta en cero");
    run(d, t, 1000, DRIVE_STOP, true);
    check(d.left() == 0, "la rampa de friccion acaba parando del todo");
    check(d.stopCause() == STOP_RELEASED, "parada por soltar, no por timeout");
  }

  /* ---- 4. inercia --------------------------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.setBrakeMode(BRAKE_COAST);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 200, "en modo inercia tambien se acelera en rampa");

    d.command(DRIVE_STOP, t);
    t += 10; d.update(t);
    check(d.left() == 0 && d.right() == 0, "en inercia el PWM se corta al soltar");
  }

  /* ---- 5. cambio de sentido ----------------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);

    int prev = d.left();
    bool jumped = false, sawZero = false;
    for (int i = 0; i < 200; i++) {
      t += 10; d.command(DRIVE_BACKWARD, t); d.update(t);
      const int now = d.left();
      if ((prev > 0 && now < 0) || (prev < 0 && now > 0)) jumped = true;
      if (now == 0) sawZero = true;
      prev = now;
    }
    check(!jumped, "nunca salta de un sentido al contrario sin pasar por cero");
    check(sawZero, "el cambio de sentido pasa por cero");
    check(d.left() == -200, "termina a fondo en el sentido nuevo");
  }

  /* ---- 6. failsafe de comunicacion ----------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 1000, DRIVE_FORWARD, true);
    check(d.left() == 200, "rodando antes de cortar la comunicacion");

    /* Nadie renueva la orden. */
    run(d, t, 500, DRIVE_STOP, false);
    check(d.left() == 200, "antes del timeout NO para (un paquete perdido no cuenta)");
    run(d, t, 200, DRIVE_STOP, false);
    check(d.left() == 0 && d.right() == 0, "pasado el timeout corta en seco");
    check(d.stopCause() == STOP_COMM_LOST, "la causa es perdida de comunicacion");
    check(d.commLost(), "commLost() lo refleja");

    /* El latido por si solo NO puede revivir el movimiento. */
    d.heartbeat(t); d.update(t + 10); t += 10;
    check(d.left() == 0, "un latido no reanuda el movimiento por si solo");
    check(d.stopCause() == STOP_RELEASED, "el latido si limpia el aviso de enlace");

    /* Una orden nueva si vuelve a mover. */
    d.command(DRIVE_FORWARD, t);
    run(d, t, 1500, DRIVE_FORWARD, true);
    check(d.left() == 200, "tras recuperar el enlace vuelve a obedecer");
  }

  /* ---- 7. el latido no mantiene vivo un movimiento ------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 1000, DRIVE_FORWARD, true);
    /* Solo latidos: el panel esta vivo pero ya nadie manda direccion. */
    bool sawCommLost = false;
    for (uint32_t i = 0; i < 1200; i += 10) {
      t += 10; d.heartbeat(t); d.update(t);
      if (d.stopCause() == STOP_COMM_LOST) sawCommLost = true;
    }
    check(d.left() == 0, "latidos sin ordenes no mantienen el carrito en marcha");
    check(sawCommLost,   "la parada se registro como perdida de enlace");
    /* Con el enlace vivo, el latido posterior deja de dar el aviso: el
     * carrito esta parado, no incomunicado. */
    check(d.stopCause() == STOP_RELEASED,
          "con latidos llegando, el aviso de enlace se limpia");
  }

  /* ---- 8. parada de emergencia --------------------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(255);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 255, "a fondo antes de la emergencia");

    d.emergencyStop(t);
    check(d.left() == 0 && d.right() == 0, "la emergencia corta en el acto");
    check(d.stopCause() == STOP_EMERGENCY, "causa: emergencia");

    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 0, "con la emergencia puesta no se mueve aunque se insista");
    check(d.emergency(), "la emergencia sigue activa");

    d.resume(t);
    check(d.left() == 0, "reanudar no arranca el carrito por si solo");
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 255, "tras reanudar vuelve a obedecer");
  }

  /* ---- 9. giro sobre el eje ------------------------------------------ */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_LEFT, t);
    run(d, t, 2000, DRIVE_LEFT, true);
    check(d.left() < 0 && d.right() > 0, "girar a la izquierda opone los dos lados");
    check(d.left() == -d.right(),        "el giro es simetrico");
    check(d.right() == 170,              "el giro aplica el recorte del 85%");

    d.command(DRIVE_RIGHT, t);
    run(d, t, 2000, DRIVE_RIGHT, true);
    check(d.left() > 0 && d.right() < 0, "girar a la derecha invierte los lados");
  }

  /* ---- 10. el slider recorta en caliente ----------------------------- */
  {
    DriveLogic d; uint32_t t = 1000;
    d.begin(tuning(), t); d.setSpeedLimit(255);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true);
    d.setSpeedLimit(100);
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 100, "bajar el tope de velocidad recorta la salida");

    d.setSpeedLimit(999);
    check(d.speedLimit() == 255, "el tope nunca supera el maximo del PWM");
    d.setSpeedLimit(10);
    run(d, t, 2000, DRIVE_FORWARD, true);
    check(d.left() == 45, "por debajo del minimo util se sube a DRIVE_MIN_DUTY");
  }

  /* ---- 11. desbordamiento de millis() -------------------------------- */
  {
    DriveLogic d;
    uint32_t t = 0xFFFFFC00u;             /* ~1 s antes de dar la vuelta */
    d.begin(tuning(), t); d.setSpeedLimit(200);
    d.command(DRIVE_FORWARD, t);
    run(d, t, 2000, DRIVE_FORWARD, true); /* cruza el desbordamiento */
    check(d.left() == 200, "sigue rodando al dar la vuelta millis()");
    run(d, t, 800, DRIVE_STOP, false);
    check(d.left() == 0 && d.stopCause() == STOP_COMM_LOST,
          "el failsafe tambien funciona despues del desbordamiento");
  }

  printf("   %d comprobaciones, %d fallos\n", g_run, g_fail);
  return g_fail ? 1 : 0;
}
