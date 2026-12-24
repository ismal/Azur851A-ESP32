// Globals of the simulated hardware, and the CHECK macro. Include once per test program.
#pragma once
#include <vector>
#include "Arduino.h"
#include "Preferences.h"
#include "WiFi.h"

uint32_t fakeMs = 5000;
int buttonLevel = HIGH;
HardwareSerial Serial, Serial1;
Esp ESP;
Flash flash;
Radio WiFi;

int checks = 0, failures = 0;
#define CHECK(condition) do { \
    checks++; \
    if (!(condition)) { failures++; printf("FAILED line %d: %s\n", __LINE__, #condition); } \
  } while (0)

inline int finish(const char* name) {
  printf("%s: %d checks, %d failed\n", name, checks, failures);
  return failures ? 1 : 0;
}
