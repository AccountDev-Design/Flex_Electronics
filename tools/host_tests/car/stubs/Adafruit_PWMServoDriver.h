/* Adafruit_PWMServoDriver.h de mentira. Firmas copiadas a mano del
 * encabezado real de adafruit/Adafruit-PWM-Servo-Driver-Library (v2.4.x).
 * La libreria real depende ademas de Adafruit BusIO. */
#pragma once
#include <Arduino.h>
#include <Wire.h>
class Adafruit_PWMServoDriver {
 public:
  Adafruit_PWMServoDriver();
  Adafruit_PWMServoDriver(const uint8_t addr);
  Adafruit_PWMServoDriver(const uint8_t addr, TwoWire &i2c);
  bool     begin(uint8_t prescale = 0);
  void     reset();
  void     sleep();
  void     wakeup();
  void     setPWMFreq(float freq);
  void     setOutputMode(bool totempole);
  uint16_t getPWM(uint8_t num, bool off = false);
  uint8_t  setPWM(uint8_t num, uint16_t on, uint16_t off);
  void     setPin(uint8_t num, uint16_t val, bool invert = false);
  void     writeMicroseconds(uint8_t num, uint16_t Microseconds);
  void     setOscillatorFrequency(uint32_t freq);
  uint32_t getOscillatorFrequency();
};
