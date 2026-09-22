#!/usr/bin/env bash
# ============================================================================
#  Pruebas en el PC del carrito robotico (robot_car_s3/).
#
#  QUE COMPRUEBA Y QUE NO
#  ----------------------
#  1. Pruebas de logica REALES: compila drive_logic.cpp y suspension_map.cpp
#     tal cual estan en el firmware y los ejercita con un reloj simulado.
#     Lo que pasa aqui, pasa en la placa: es el mismo codigo.
#
#  2. Pruebas del panel web: ejecuta el JavaScript que va dentro del
#     firmware sobre un DOM minimo y comprueba que los botones mandan los
#     comandos correctos y que la telemetria se pinta sin romperse.
#
#  3. Comprobacion de compilacion de los modulos que si tocan hardware
#     (motores, suspension, camara, servidor) contra unos encabezados de
#     mentira que estan en stubs/. Esos encabezados reproducen las FIRMAS
#     reales de arduino-esp32 2.0.17, esp32-camera 2.0.4, esp-idf 4.4.7 y
#     Adafruit PWM Servo Driver 2.4.x, copiadas a mano de los originales.
#
#     Esto detecta errores de sintaxis, de tipos, de numero de argumentos y
#     de nombres de campo. NO sustituye a compilar de verdad para el
#     ESP32-S3: no comprueba el enlazado, ni el tamano del binario, ni nada
#     que dependa del compilador xtensa.
#
#  Uso:  tools/host_tests/car/run_car.sh
#  Requiere: g++ y python3. node es opcional (solo para el panel web).
# ============================================================================
set -e
cd "$(dirname "$0")"
SRC=../../../robot_car_s3
CXX="${CXX:-g++} -std=gnu++17 -Wall -Wextra"
OUT="${TMPDIR:-/tmp}"

echo "== Logica de traccion (rampas, frenado, failsafe) =="
$CXX -O1 -I$SRC test_drive.cpp $SRC/drive_logic.cpp -o "$OUT/car_test_drive"
"$OUT/car_test_drive"

echo "== Logica de suspension (calibracion, recorrido, PCA9685) =="
$CXX -O1 -I$SRC test_suspension.cpp $SRC/suspension_map.cpp -o "$OUT/car_test_susp"
"$OUT/car_test_susp"

echo "== Panel web (HTML/JS del firmware, sobre un DOM de mentira) =="
if command -v node >/dev/null 2>&1; then
  node check_ui.js
else
  echo "   (saltado: no hay node en este equipo)"
fi

echo "== Mapa de GPIO (conflictos con camara, PSRAM, flash y USB) =="
python3 check_pins.py

echo "== Compilacion de los modulos de hardware (contra stubs) =="
for f in motors.cpp suspension.cpp camera_stream.cpp car_server.cpp; do
  printf '   %-20s' "$f"
  $CXX -c -o /dev/null -Istubs -I$SRC "$SRC/$f"
  echo "ok"
done
printf '   %-20s' "robot_car_s3.ino"
$CXX -c -o /dev/null -Istubs -I$SRC ino_check.cpp
echo "ok"

echo "== Variantes de configuracion =="
printf '   %-30s' "arduino-esp32 3.x (LEDC)"
$CXX -c -o /dev/null -DESP_ARDUINO_VERSION_MAJOR=3 -Istubs -I$SRC $SRC/motors.cpp
echo "ok"
printf '   %-30s' "freno activo activado"
$CXX -c -o /dev/null -DL298N_ALLOW_ACTIVE_BRAKE=1 -Istubs -I$SRC $SRC/motors.cpp
echo "ok"
printf '   %-30s' "sin WebSocket (respaldo HTTP)"
$CXX -c -o /dev/null -DCAR_TEST_NO_WS -Istubs -I$SRC $SRC/car_server.cpp 2>/dev/null
echo "ok"

echo
echo "Todo correcto. Recuerda: esto es compilacion y logica, NO hardware."
