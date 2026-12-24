#include "WifiSetup.h"
#include <WiFi.h>
#include "config.h"

static const uint32_t ATTEMPT_MS   = 20000;  // give up joining after this long
static const uint32_t REJOIN_MS    = 6000;   // retry within an attempt
static const uint32_t RETRY_MS     = 30000;  // pause between attempts while the AP is open
static const uint32_t AP_LINGER_MS = 60000;  // keep the AP after a successful setup so the page can show the new address
static const uint32_t REPLY_MS     = 500;    // let the HTTP reply out before the network changes

// SSIDs may be UTF-8, so bytes above 0x7E pass through unchanged.
static void jsonText(String& out, const String& s) {
  out += '"';
  for (size_t i = 0; i < s.length(); i++) {
    const char c = s[i];
    if (c == '"' || c == '\\') out += '\\';
    if ((uint8_t)c < 0x20 || c == 0x7F) out += '?';
    else out += c;
  }
  out += '"';
}

static bool validPassword(const String& p) {
  if (p.length() < 8 || p.length() > 63) return false;
  for (size_t i = 0; i < p.length(); i++) {
    if (p[i] < 0x20 || p[i] > 0x7E) return false;
  }
  return true;
}

static bool isHexKey(const String& p) {
  if (p.length() != 64) return false;
  for (size_t i = 0; i < p.length(); i++) {
    if (!isxdigit((unsigned char)p[i])) return false;
  }
  return true;
}

void WifiSetup::begin() {
  prefs_.begin("net", false);
  ssid_ = prefs_.getString("ssid", "");
  password_ = prefs_.getString("pass", "");
  apPassword_ = prefs_.getString("appass", DEFAULT_AP_PASSWORD);

  WiFi.persistent(false);         // this class remembers the network itself
  WiFi.setAutoReconnect(false);   // and reconnects itself
  WiFi.setHostname(HOSTNAME);
  if (ssid_.length()) startAttempt(ssid_, password_);
  else startAp();
}

void WifiSetup::startAp() {
  apStopPending_ = false;
  if (apOn_) return;
  apOn_ = WiFi.softAP(AP_SSID, apPassword_.c_str());
  Serial.printf("Access point '%s' %s, open http://%s\n", AP_SSID, apOn_ ? "started" : "FAILED",
                WiFi.softAPIP().toString().c_str());
}

void WifiSetup::stopAp() {
  apStopPending_ = false;
  if (!apOn_) return;
  WiFi.softAPdisconnect(true);
  apOn_ = false;
  Serial.println("Access point stopped");
}

void WifiSetup::startAttempt(const String& ssid, const String& password) {
  trySsid_ = ssid;
  tryPassword_ = password;
  attempting_ = true;
  connected_ = false;
  attemptMs_ = joinMs_ = millis();
  Serial.printf("Connecting to WiFi '%s'\n", trySsid_.c_str());
  WiFi.begin(trySsid_.c_str(), tryPassword_.length() ? tryPassword_.c_str() : nullptr);
}

void WifiSetup::onJoined() {
  attempting_ = false;
  connected_ = wasConnected_ = true;
  Serial.printf("Connected. Open http://%s or http://%s.local\n",
                WiFi.localIP().toString().c_str(), HOSTNAME);
  if (trial_ == TRIAL_RUNNING) {
    ssid_ = trySsid_;
    password_ = tryPassword_;
    prefs_.putString("ssid", ssid_);
    prefs_.putString("pass", password_);
    trial_ = TRIAL_OK;
    apStopPending_ = apOn_;
    apStopMs_ = millis();
  } else {
    stopAp();
  }
}

void WifiSetup::onAttemptFailed() {
  const bool notFound = WiFi.status() == WL_NO_SSID_AVAIL;
  attempting_ = false;
  attemptMs_ = millis();
  WiFi.disconnect();
  Serial.printf("Could not join '%s'\n", trySsid_.c_str());
  if (trial_ == TRIAL_RUNNING) {
    trial_ = TRIAL_FAILED;
    trialError_ = notFound ? "Network not found. It must be a 2.4 GHz network in range."
                           : "Could not join. Check the password.";
    if (ssid_.length() && !apOn_) {  // go back to the network that worked before
      startAttempt(ssid_, password_);
      return;
    }
  }
  startAp();
}

void WifiSetup::loop() {
  const uint32_t now = millis();
  const bool up = WiFi.status() == WL_CONNECTED;

  if (trialPending_ && now - actionMs_ > REPLY_MS) {
    trialPending_ = false;
    WiFi.disconnect();
    startAttempt(trySsid_, tryPassword_);
    return;
  }
  if (apRestartPending_ && now - actionMs_ > REPLY_MS) {
    apRestartPending_ = false;
    if (apOn_) {
      stopAp();
      startAp();
    }
  }
  if (trialPending_) return;

  if (attempting_) {
    // Name check: the status can still be that of the previous network for a moment.
    if (up && WiFi.SSID() == trySsid_) onJoined();
    else if (now - attemptMs_ > ATTEMPT_MS) onAttemptFailed();
    else if (!up && WiFi.status() != WL_IDLE_STATUS && now - joinMs_ > REJOIN_MS) {
      joinMs_ = now;
      WiFi.disconnect();
      WiFi.begin(trySsid_.c_str(), tryPassword_.length() ? tryPassword_.c_str() : nullptr);
    }
  } else if (connected_) {
    if (!up) startAttempt(ssid_, password_);
  } else if (ssid_.length() && now - attemptMs_ > RETRY_MS && WiFi.softAPgetStationNum() == 0 &&
             WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
    // Joining can move the AP to another channel, so only retry while nobody is using it.
    startAttempt(ssid_, password_);
  }

  if (apStopPending_ && connected_ && now - apStopMs_ > AP_LINGER_MS) stopAp();
}

const char* WifiSetup::connectTo(const String& ssid, const String& password) {
  if (ssid.length() == 0 || ssid.length() > 32) return "Choose a network first.";
  if (password.length() && !validPassword(password) && !isHexKey(password))
    return "A WiFi password has 8 to 63 characters.";
  if (trialPending_ || trial_ == TRIAL_RUNNING) return "Already connecting, please wait.";
  trySsid_ = trialSsid_ = ssid;
  tryPassword_ = password;
  trial_ = TRIAL_RUNNING;
  trialError_ = "";
  trialPending_ = true;
  attempting_ = false;
  actionMs_ = millis();
  return nullptr;
}

const char* WifiSetup::setApPassword(const String& password) {
  if (!validPassword(password)) return "The password must have 8 to 63 plain characters.";
  if (prefs_.putString("appass", password) == 0) return "Could not save the password.";
  apPassword_ = password;
  apRestartPending_ = true;
  actionMs_ = millis();
  return nullptr;
}

String WifiSetup::stateJson() const {
  static const char* const TRIALS[] = { "", "running", "ok", "failed" };
  String o = "{\"connected\":";
  o += connected_ ? "true" : "false";
  o += ",\"connecting\":";
  o += attempting_ ? "true" : "false";
  o += ",\"ssid\":";
  jsonText(o, ssid_);
  o += ",\"ip\":";
  jsonText(o, connected_ ? WiFi.localIP().toString() : String());
  o += ",\"host\":";
  jsonText(o, HOSTNAME);
  o += ",\"ap\":";
  o += apOn_ ? "true" : "false";
  o += ",\"apSsid\":";
  jsonText(o, AP_SSID);
  o += ",\"apDefault\":";
  o += apPassword_ == DEFAULT_AP_PASSWORD ? "true" : "false";
  o += ",\"trial\":";
  jsonText(o, TRIALS[trial_]);
  o += ",\"trialSsid\":";
  jsonText(o, trialSsid_);
  o += ",\"trialError\":";
  jsonText(o, trialError_);
  o += '}';
  return o;
}

String WifiSetup::scanJson(bool start) {
  int n = WiFi.scanComplete();
  // The radio can't scan while it is joining a network.
  if (start && n != WIFI_SCAN_RUNNING && !attempting_ && !trialPending_) {
    WiFi.scanNetworks(true);
    n = WiFi.scanComplete();
  }
  String o = "{\"scanning\":";
  o += n == WIFI_SCAN_RUNNING ? "true" : "false";
  o += ",\"failed\":";
  o += n == WIFI_SCAN_FAILED ? "true" : "false";
  o += ",\"networks\":[";
  bool first = true;
  for (int i = 0; i < n; i++) {     // sorted by signal strength
    const String name = WiFi.SSID(i);
    bool skip = name.length() == 0;  // hidden
    for (int k = 0; k < i && !skip; k++) skip = WiFi.SSID(k) == name;  // same name, weaker signal
    if (skip) continue;
    if (!first) o += ',';
    first = false;
    o += "{\"s\":";
    jsonText(o, name);
    o += ",\"r\":";
    o += WiFi.RSSI(i);
    o += ",\"e\":";
    o += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? 0 : 1;
    o += '}';
  }
  o += "]}";
  return o;
}
