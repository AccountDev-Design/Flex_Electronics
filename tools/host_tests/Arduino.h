#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <math.h>
#include <algorithm>
using std::min; using std::max;
typedef uint8_t byte;
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define IRAM_ATTR
#define constrain(a,l,h) ((a)<(l)?(l):((a)>(h)?(h):(a)))
extern uint32_t g_simMillis;
inline uint32_t millis(){ return g_simMillis; }
inline uint32_t micros(){ return g_simMillis*1000u; }
inline long random(long n){ return n>0 ? (long)(rand()%n) : 0; }
inline long random(long a,long b){ return b>a ? a+(long)(rand()%(b-a)) : a; }
inline void randomSeed(unsigned s){ srand(s); }
inline uint32_t esp_random(){ return (uint32_t)rand(); }
inline void delay(uint32_t){}
inline void delayMicroseconds(uint32_t){}
