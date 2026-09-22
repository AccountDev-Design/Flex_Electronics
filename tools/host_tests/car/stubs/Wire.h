/* Wire.h de mentira (firmas de arduino-esp32 2.0.17 libraries/Wire). */
#pragma once
#include <Arduino.h>
class TwoWire {
 public:
  bool    begin(int sda, int scl, uint32_t frequency = 0);
  void    beginTransmission(uint8_t address);
  uint8_t endTransmission(bool sendStop = true);
  size_t  write(uint8_t data);
  uint8_t requestFrom(uint8_t address, size_t size);
  int     read();
};
extern TwoWire Wire;
