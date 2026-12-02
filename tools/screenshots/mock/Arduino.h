#pragma once
// Host stand-in for the few Arduino calls the screen code makes.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define HIGH 1
#define LOW 0
#define PROGMEM

inline int digitalRead(int) { return HIGH; }   // buttons not pressed
inline uint32_t millis() { return 0; }

struct EspClass {
  uint32_t getFreeHeap() { return 214000; }
  uint32_t getMinFreeHeap() { return 205000; }
};
extern EspClass ESP;
