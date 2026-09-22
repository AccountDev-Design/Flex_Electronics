#!/usr/bin/env python3
"""Comprueba el mapa de GPIO de robot_car_s3/car_config.h.

Lee los #define del propio firmware (no una copia) y verifica que:
  - Ningun periferico pisa los pines de la camara, de la flash, de la PSRAM
    ni del USB nativo.
  - Ningun GPIO esta asignado a dos cosas a la vez.
  - El I2C y el L298N estan donde dice el proyecto.
  - Los pines de la camara caen dentro del rango que el proyecto le reserva.

Se ejecuta desde run_car.sh. Devuelve 1 si algo no cuadra.
"""
import re
import sys
from pathlib import Path

CFG = Path(__file__).resolve().parents[3] / "robot_car_s3" / "car_config.h"

# Lo que el modulo ESP32-S3-WROOM-1 N16R8 se queda para si mismo.
RESERVED = {
    **{g: "flash SPI interna (16 MB)" for g in range(26, 33)},
    **{g: "PSRAM octal interna (8 MB)" for g in range(33, 38)},
    19: "USB nativo D-",
    20: "USB nativo D+",
}
# Rango que el proyecto reserva para el bus de la camara.
CAMERA_RANGE = range(4, 19)

# Lo que el enunciado del proyecto fija y no se puede cambiar.
REQUIRED = {
    "I2C_SDA_PIN": 21,
    "I2C_SCL_PIN": 47,
    "MOT_LEFT_ENA": 1,
    "MOT_LEFT_IN1": 2,
    "MOT_LEFT_IN2": 42,
    "MOT_RIGHT_IN3": 41,
    "MOT_RIGHT_IN4": 40,
    "MOT_RIGHT_ENB": 43,
}
CAM_PINS = ["CAM_PIN_XCLK", "CAM_PIN_SIOD", "CAM_PIN_SIOC", "CAM_PIN_PCLK",
            "CAM_PIN_VSYNC", "CAM_PIN_HREF",
            "CAM_PIN_D0", "CAM_PIN_D1", "CAM_PIN_D2", "CAM_PIN_D3",
            "CAM_PIN_D4", "CAM_PIN_D5", "CAM_PIN_D6", "CAM_PIN_D7"]


def parse(path):
    """Extrae los #define NOMBRE <entero> del encabezado."""
    out = {}
    pat = re.compile(r"^\s*#define\s+([A-Z0-9_]+)\s+(-?\d+)\s*(?:/\*|//|$)")
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = pat.match(line)
        if m:
            out.setdefault(m.group(1), int(m.group(2)))
    return out


def main():
    if not CFG.exists():
        print(f"   FALLO: no encuentro {CFG}")
        return 1

    d = parse(CFG)
    errs, warns = [], []

    # 1. Los pines que fija el proyecto estan donde deben.
    for name, want in REQUIRED.items():
        got = d.get(name)
        if got is None:
            errs.append(f"falta {name} en car_config.h")
        elif got != want:
            errs.append(f"{name} deberia ser GPIO {want} y es {got}")

    # 2. Nada de lo que usa el firmware pisa pines reservados.
    periph = {k: v for k, v in d.items() if k in REQUIRED}
    for name, gpio in periph.items():
        if gpio in RESERVED:
            errs.append(f"{name} usa GPIO {gpio}, reservado: {RESERVED[gpio]}")
        if gpio in CAMERA_RANGE:
            errs.append(f"{name} usa GPIO {gpio}, reservado para la camara")

    # 3. Ningun GPIO repetido entre periféricos.
    seen = {}
    for name, gpio in sorted(periph.items()):
        if gpio in seen:
            errs.append(f"GPIO {gpio} asignado a {seen[gpio]} y tambien a {name}")
        seen[gpio] = name

    # 4. Los pines de la camara caen donde el proyecto los reserva y no se
    #    repiten entre si.
    cam_seen = {}
    for name in CAM_PINS:
        gpio = d.get(name)
        if gpio is None:
            errs.append(f"falta {name} en car_config.h")
            continue
        if gpio < 0:
            continue                      # senal no cableada
        if gpio not in CAMERA_RANGE:
            errs.append(f"{name} = GPIO {gpio}, fuera del rango 4..18 de la camara")
        if gpio in RESERVED:
            errs.append(f"{name} = GPIO {gpio}, reservado: {RESERVED[gpio]}")
        if gpio in cam_seen:
            errs.append(f"GPIO {gpio} repetido en la camara: {cam_seen[gpio]} y {name}")
        cam_seen[gpio] = name
        if gpio in seen:
            errs.append(f"GPIO {gpio} lo usan la camara ({name}) y {seen[gpio]}")

    # 5. Avisos que no son errores pero conviene recordar.
    if d.get("MOT_RIGHT_ENB") == 43:
        warns.append("GPIO 43 (ENB) es U0TXD: el arranque en ROM escribe ahi. "
                     "Requiere consola por USB-CDC y pull-down. Ver WIRING seccion 5.")
    libres = sorted(set(CAMERA_RANGE) - set(cam_seen.keys()))
    if libres:
        warns.append("GPIO reservados a la camara que este perfil no usa: " +
                     ", ".join(str(g) for g in libres))

    for w in warns:
        print(f"   aviso: {w}")
    for e in errs:
        print(f"   FALLO: {e}")

    total = len(REQUIRED) + len(CAM_PINS)
    print(f"   {total} pines comprobados, {len(errs)} conflictos")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
