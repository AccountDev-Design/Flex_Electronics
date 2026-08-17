#!/usr/bin/env bash
# Pruebas de logica en el PC (sin ESP32).
#
# Compilan los modulos de verdad del firmware contra un Arduino.h de
# mentira y un simulador 2D, para poder comprobar de forma repetible que
# la navegacion no choca, que no se queda en bucle y que los mensajes de
# la OLED se parten bien en paginas.
set -e
cd "$(dirname "$0")"
SRC=../../src
CXX="${CXX:-g++} -std=gnu++17 -O1 -I. -I$SRC -DDEBUG_SERIAL=0 -Wall"

echo "== Navegacion (maquina de estados, anti-atasco, failsafe) =="
$CXX world.cpp test_nav.cpp $SRC/navigation.cpp -o testnav && ./testnav

echo "== OLED (typewriter, paginado, tildes) =="
$CXX test_text.cpp $SRC/oled_face.cpp -o testtext && ./testtext

echo "== Barrido de robustez (60 rincones + 30 cajas cerradas) =="
$CXX world.cpp sweep.cpp $SRC/navigation.cpp -o sweep && ./sweep
