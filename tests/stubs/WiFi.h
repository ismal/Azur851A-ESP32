// Simulated radio: joining a network takes 1.5 s, getting an address 1 s more.
#pragma once
#include <map>
#include "Arduino.h"

enum wl_status_t { WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL = 1, WL_CONNECTED = 3, WL_DISCONNECTED = 6 };
#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)
#define WIFI_AUTH_OPEN 0
#define WIFI_OFF 0
#define WIFI_ALL_CHANNEL_SCAN 1
enum arduino_event_id_t { ARDUINO_EVENT_WIFI_STA_GOT_IP, ARDUINO_EVENT_WIFI_STA_DISCONNECTED };
struct arduino_event_info_t { struct { int reason = 0; } wifi_sta_disconnected; };
enum { WIFI_REASON_AUTH_EXPIRE = 2, WIFI_REASON_ASSOC_LEAVE = 8, WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT = 15, WIFI_REASON_BEACON_TIMEOUT = 200, WIFI_REASON_NO_AP_FOUND = 201 };

struct Radio {
  std::map<std::string, std::string> air;  // networks in range: name -> password
  std::string joined, wanted, password;
  bool ap = false, apBroken = false;
  std::string apPassword;
  int clients = 0, begins = 0, scan = WIFI_SCAN_FAILED;
  std::string found;                       // name of the one network a scan finds
  uint32_t since = 0;
  bool busy = false;
  wl_status_t state = WL_DISCONNECTED;
  std::function<void(arduino_event_id_t, arduino_event_info_t)> gotIp, gone;
  uint32_t lateAddress = 0;                // a message about the old connection that is still to come
  uint32_t downAt = 0;                     // like the real one, disconnecting takes a moment

  bool hangs = false;                      // trying to join never ends, not even with an error
  bool rejectsEarly = false;               // a wrong password ends in "auth expire", for which the library keeps its status

  void lost(int reason) { arduino_event_info_t i; i.wifi_sta_disconnected.reason = reason; if (gone) gone(ARDUINO_EVENT_WIFI_STA_DISCONNECTED, i); }
  void tick() {
    if (downAt && millis() >= downAt) { downAt = 0; joined = ""; state = WL_DISCONNECTED; lost(WIFI_REASON_ASSOC_LEAVE); }
    if (lateAddress && millis() >= lateAddress) { lateAddress = 0; if (gotIp) gotIp(ARDUINO_EVENT_WIFI_STA_GOT_IP, {}); }
    if (busy && !hangs && millis() - since > 1500) {
      if (!air.count(wanted)) { state = WL_NO_SSID_AVAIL; busy = false; lost(WIFI_REASON_NO_AP_FOUND); }
      else if (air[wanted] != password) { if (!rejectsEarly) state = WL_DISCONNECTED; busy = false; lost(rejectsEarly ? WIFI_REASON_AUTH_EXPIRE : WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT); }
      else if (millis() - since > 2500) { state = WL_CONNECTED; joined = wanted; busy = false; if (gotIp) gotIp(ARDUINO_EVENT_WIFI_STA_GOT_IP, {}); }
      else if (!downAt) state = WL_IDLE_STATUS;
    }
    if (state == WL_CONNECTED && !air.count(joined)) { state = WL_DISCONNECTED; joined = ""; lost(WIFI_REASON_BEACON_TIMEOUT); }
  }
  void mode(int) {}
  void persistent(bool) {}
  void setAutoReconnect(bool) {}
  void setHostname(const char*) {}
  bool sleeps = true;
  bool setSleep(bool on) { sleeps = on; return true; }
  void setScanMethod(int) {}
  bool softAP(const char*, const char* p) { if (apBroken) return false; ap = true; apPassword = p; return true; }
  // The router ends the connection with a reason for which the library keeps its status
  void authExpired() { lost(WIFI_REASON_AUTH_EXPIRE); }
  void softAPdisconnect(bool) { ap = false; }
  IPAddress softAPIP() const { return {}; }
  IPAddress localIP() const { return {}; }
  int softAPgetStationNum() { return clients; }
  void begin(const char* s, const char* p) { wanted = s; password = p ? p : ""; since = millis(); busy = true; begins++; }
  void onEvent(std::function<void(arduino_event_id_t, arduino_event_info_t)> f, arduino_event_id_t e) { (e == ARDUINO_EVENT_WIFI_STA_GOT_IP ? gotIp : gone) = f; }
  void disconnect() { busy = false; if (state == WL_CONNECTED) { downAt = millis() + 100; if (downAt == 0) downAt = 1; } }  // otherwise the status stays what it was
  wl_status_t status() const { return state; }
  String SSID() { return joined.size() < 32 ? joined : joined + password; }  // no room for its terminator
  String SSID(int) { return found; }
  int RSSI(int = 0) { return -50; }
  int encryptionType(int) { return 3; }
  int scanComplete() const { return scan; }
  void scanNetworks(bool) { scan = WIFI_SCAN_RUNNING; }
};
extern Radio WiFi;
