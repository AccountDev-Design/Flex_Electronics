/* Arduino.h de mentira, SOLO para las pruebas en el PC del carrito.
 * Declara lo minimo que usa robot_car_s3/ con las mismas firmas que
 * arduino-esp32. NO reproduce el comportamiento: sirve para comprobar
 * sintaxis, tipos y coherencia, no para simular la placa. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define PROGMEM
#define IRAM_ATTR
#define HIGH 1
#define LOW  0
#define INPUT  0x01
#define OUTPUT 0x03
#define constrain(a,l,h) ((a)<(l)?(l):((a)>(h)?(h):(a)))

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

uint32_t millis();
uint32_t micros();
void     delay(uint32_t ms);
void     delayMicroseconds(uint32_t us);
void     pinMode(uint8_t pin, uint8_t mode);
void     digitalWrite(uint8_t pin, uint8_t value);
int      digitalRead(uint8_t pin);
bool     psramFound();

/* ---- LEDC: mismas firmas que cores/esp32/esp32-hal-ledc.h ---- */
#if ESP_ARDUINO_VERSION_MAJOR >= 3
bool     ledcAttach(uint8_t pin, uint32_t freq, uint8_t resolution);
bool     ledcWrite(uint8_t pin, uint32_t duty);
bool     ledcDetach(uint8_t pin);
#else
uint32_t ledcSetup(uint8_t channel, uint32_t freq, uint8_t resolution_bits);
void     ledcWrite(uint8_t channel, uint32_t duty);
void     ledcAttachPin(uint8_t pin, uint8_t channel);
void     ledcDetachPin(uint8_t pin);
#endif

/* ---- String / IPAddress (lo justo para WiFi.softAPIP().toString()) ---- */
class String {
 public:
  String(const char *s = "") { strncpy(buf, s, sizeof(buf) - 1); buf[sizeof(buf)-1] = 0; }
  const char *c_str() const { return buf; }
 private:
  char buf[64];
};

class IPAddress {
 public:
  IPAddress() {}
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) { (void)a;(void)b;(void)c;(void)d; }
  String toString() const { return String("192.168.4.1"); }
};

/* ---- Serial ---- */
class HardwareSerial {
 public:
  void begin(unsigned long baud) { (void)baud; }
  int  printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
};
extern HardwareSerial Serial;

/* ---- ESP ---- */
class EspClass {
 public:
  uint32_t getFreeHeap();
  size_t   getFreePsram();
};
extern EspClass ESP;

/* ---- portMUX (FreeRTOS/ESP32) ---- */
typedef struct { int dummy; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
void portENTER_CRITICAL(portMUX_TYPE *mux);
void portEXIT_CRITICAL(portMUX_TYPE *mux);
