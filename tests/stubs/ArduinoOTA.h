#pragma once
struct Ota {
  void setHostname(const char*) {}
  void setPassword(const char*) {}
  void onStart(void (*)()) {}
  void begin() {}
  void handle() {}
};
static Ota ArduinoOTA;
