// The part of the flash that a new firmware goes to.
#pragma once
#include "Arduino.h"

struct Updater {
  size_t slot = 1966080, size = 0;  // size: 0 = no update is going on
  std::string written;
  bool installed = false, broken = false;  // broken: the flash can't be written
  const char* error = "No Error";
  bool begin(size_t n) {
    if (size) return false;
    written.clear(); installed = false; error = "No Error";
    if (n > slot) { error = "Bad Size Given"; return false; }
    size = n;
    return true;
  }
  size_t write(uint8_t* data, size_t n) {
    if (!size) return 0;
    if (broken) { error = "Flash Write Failed"; size = 0; return 0; }
    written.append((const char*)data, n);
    return n;
  }
  bool end() {
    const bool ok = size && written.size() == size && written.find("damaged") == std::string::npos;
    if (!ok) error = "Could Not Activate The Firmware";
    size = 0;
    return installed = ok;
  }
  void abort() { size = 0; error = "Aborted"; }
  const char* errorString() { return error; }
};
static Updater Update;
