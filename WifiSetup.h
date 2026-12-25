#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <atomic>

// Keeps the ESP32 reachable:
//  - no network chosen yet: runs its own access point (AP_SSID)
//  - network chosen: joins it, reconnects when it drops, and opens the access
//    point again while it can't be reached
// The chosen network and the access point password are remembered in flash.
class WifiSetup {
public:
  void begin();
  void loop();

  bool connected() const { return connected_; }       // joined a WiFi network
  bool connecting() const { return attempting_; }
  bool reconnecting() const { return attempting_ && wasConnected_; }
  bool apActive() const { return apOn_; }
  void pageUsed() { usedMs_ = millis(); }             // call for every request from the page
  bool unsaved() const { return unsaved_; }           // the network will be forgotten at a restart

  String stateJson() const;
  String scanJson(bool start);  // start = begin a new scan; otherwise progress / results

  // Both return nullptr when accepted, otherwise a message for the user.
  // A new network is only remembered once the connection has worked.
  const char* connectTo(const String& ssid, const String& password);
  const char* setApPassword(const String& password);
  bool isApPassword(const String& password) const;

  bool forget();  // erases the network and the access point password from flash

private:
  enum Trial { TRIAL_NONE, TRIAL_RUNNING, TRIAL_OK, TRIAL_FAILED };

  void loadNetwork();
  bool saveNetwork();
  void startAp();
  void stopAp();
  void stopApLater();
  void startAttempt(const String& ssid, const String& password);
  void onJoined();
  void onAttemptFailed();
  bool apInUse();

  Preferences prefs_;
  String ssid_, password_;            // remembered network, empty = none
  String trySsid_, tryPassword_;      // network of the current attempt
  String apPassword_;
  String apRunning_;                  // password that the running access point was started with

  Trial trial_ = TRIAL_NONE;          // result of the last connectTo()
  String trialSsid_;
  const char* trialError_ = "";
  bool trialPending_ = false;
  bool attempting_ = false;
  bool connected_ = false;
  bool wasConnected_ = false;
  bool unsaved_ = false;
  std::atomic<bool> gotAddress_{false};  // since the start of this attempt; set by the WiFi task
  std::atomic<bool> notFound_{false};    // the same: why joining failed last
  uint32_t downMs_ = 0;               // last time that this attempt had no connection
  bool apOn_ = false;
  bool apWanted_ = false;             // on, or should be
  bool apRestartPending_ = false;
  bool apStopPending_ = false;
  uint32_t attemptMs_ = 0;            // start of the current attempt / end of the last one
  uint32_t joinMs_ = 0;               // last WiFi.begin()
  uint32_t actionMs_ = 0;             // when a pending action was requested
  uint32_t apStopMs_ = 0;
  uint32_t apTriedMs_ = 0;
  int stations_ = 0;                  // devices on the access point
  uint32_t stationsMs_ = 0;           // when they were counted
  uint32_t usedMs_ = 0;               // last request from the page, or new device
};
