#include "WifiSetup.h"
#include <WiFi.h>
#include "config.h"

static const uint32_t ATTEMPT_MS   = 20000;  // give up joining after this long
static const uint32_t REJOIN_MS    = 6000;   // retry within an attempt
static const uint32_t RETRY_MS     = 30000;  // pause between attempts while the AP is open
static const uint32_t AP_LINGER_MS = 60000;  // keep the AP after a successful setup so the page can show the new address
static const uint32_t AP_RETRY_MS  = 5000;   // pause before trying to start the AP again
static const uint32_t STABLE_MS    = 1000;   // a connection counts after this long, see loop()
static const uint32_t AP_IDLE_MS   = 300000; // a device on the AP that doesn't use the page for this long doesn't count
static const uint32_t REPLY_MS     = 500;    // let the HTTP reply out before the network changes

// SSIDs may be UTF-8, so bytes above 0x7E pass through unchanged.
static void jsonText(String& out, const String& s) {
  out += '"';
  for (size_t i = 0; i < s.length(); i++) {
    const char c = s[i];
    if (c == '"' || c == '\\') out += '\\';
    if ((uint8_t)c < 0x20) {
      char escaped[8];
      snprintf(escaped, sizeof(escaped), "\\u%04x", c);
      out += escaped;
    } else {
      out += c;
    }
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

// The network name and password are stored together as one value, so that a power cut
// can't leave a new name with an old password: <name length><name><password>
void WifiSetup::loadNetwork() {
  if (!prefs_.isKey("sta")) {
    // Earlier versions stored them separately. Move them over.
    ssid_ = prefs_.getString("ssid", "");
    password_ = prefs_.getString("pass", "");
    if (ssid_.length()) saveNetwork();  // if that fails, the old values stay
    return;
  }
  uint8_t data[1 + 32 + 64];
  const size_t length = prefs_.getBytesLength("sta");
  if (length < 2 || length > sizeof(data) || prefs_.getBytes("sta", data, sizeof(data)) != length) return;
  const size_t nameLength = data[0];
  if (nameLength == 0 || nameLength > 32 || 1 + nameLength > length) return;
  for (size_t i = 1; i < length; i++) (i <= nameLength ? ssid_ : password_) += (char)data[i];
}

bool WifiSetup::saveNetwork() {
  uint8_t data[1 + 32 + 64], check[sizeof(data)];
  const size_t length = 1 + ssid_.length() + password_.length();
  if (length > sizeof(data)) return false;
  data[0] = ssid_.length();
  memcpy(data + 1, ssid_.c_str(), ssid_.length());
  memcpy(data + 1 + ssid_.length(), password_.c_str(), password_.length());
  if (prefs_.putBytes("sta", data, length) != length || prefs_.getBytes("sta", check, sizeof(check)) != length ||
      memcmp(data, check, length) != 0) return false;
  for (const char* old : { "ssid", "pass" }) {
    if (prefs_.isKey(old)) prefs_.remove(old);
  }
  return true;
}

bool WifiSetup::forget() {
  return prefs_.clear();
}

bool WifiSetup::isApPassword(const String& password) const {
  return password == apPassword_;
}

void WifiSetup::begin() {
  prefs_.begin("net", false);
  loadNetwork();
  apPassword_ = prefs_.getString("appass", DEFAULT_AP_PASSWORD);

  WiFi.onEvent([this](arduino_event_id_t, arduino_event_info_t) { gotAddress_ = true; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  // WiFi.status() can't tell why it failed: for some reasons it stays what it was.
  WiFi.onEvent([this](arduino_event_id_t, arduino_event_info_t info) {
    gotAddress_ = false;
    const int reason = info.wifi_sta_disconnected.reason;
    if (reason != WIFI_REASON_ASSOC_LEAVE) notFound_ = reason == WIFI_REASON_NO_AP_FOUND;  // not our own disconnect()
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.persistent(false);         // this class remembers the network itself
  WiFi.setAutoReconnect(false);   // and reconnects itself
  WiFi.setSleep(false);           // or every tap waits until the radio wakes up
  WiFi.setHostname(HOSTNAME);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);  // with several routers or repeaters: use the strongest
  if (ssid_.length()) startAttempt(ssid_, password_);
  else startAp();
}

void WifiSetup::startAp() {
  apStopPending_ = false;
  apWanted_ = true;
  if (apOn_ && apRunning_ == apPassword_) return;
  if (apOn_) WiFi.softAPdisconnect(true);  // restart it with the new password
  apTriedMs_ = millis();
  apRunning_ = apPassword_;
  apOn_ = WiFi.softAP(AP_SSID, apPassword_.c_str());
  Serial.printf("Access point '%s' %s, open http://%s\n", AP_SSID, apOn_ ? "started" : "FAILED",
                WiFi.softAPIP().toString().c_str());
}

void WifiSetup::stopAp() {
  apStopPending_ = false;
  apWanted_ = false;
  if (!apOn_) return;
  WiFi.softAPdisconnect(true);
  apOn_ = false;
  stations_ = 0;
  Serial.println("Access point stopped");
}

void WifiSetup::startAttempt(const String& ssid, const String& password) {
  trySsid_ = ssid;
  tryPassword_ = password;
  attempting_ = true;
  connected_ = false;
  gotAddress_ = notFound_ = false;
  attemptMs_ = joinMs_ = downMs_ = millis();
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
    trial_ = TRIAL_OK;
    unsaved_ = !saveNetwork();
    stopApLater();
  } else if (trial_ != TRIAL_NONE) {
    stopApLater();  // leave some time to read the result
  } else {
    stopAp();
  }
}

void WifiSetup::stopApLater() {
  apStopPending_ = apWanted_ = apOn_;
  apStopMs_ = millis();
}

void WifiSetup::onAttemptFailed() {
  attempting_ = false;
  attemptMs_ = millis();
  WiFi.disconnect();
  Serial.printf("Could not join '%s'\n", trySsid_.c_str());
  if (trial_ == TRIAL_RUNNING) {
    trial_ = TRIAL_FAILED;
    trialError_ = notFound_ ? "Network not found. It must be a 2.4 GHz network in range."
                           : "Could not join. Check the password. The network must use WPA2 or newer.";
    if (ssid_.length() && (!apOn_ || !apInUse())) {  // go back to the network that worked before
      startAttempt(ssid_, password_);
      return;
    }
  } else if (trial_ == TRIAL_OK) {
    trial_ = TRIAL_NONE;  // no longer true
  }
  startAp();
}

// Joining a network can move the access point to another channel, which cuts off its users.
// A phone that joined by itself and lies somewhere doesn't count, or this device would stay
// off your network for as long as the phone is there.
bool WifiSetup::apInUse() {
  if (millis() - stationsMs_ >= 1000) {
    stationsMs_ = millis();
    const int n = WiFi.softAPgetStationNum();
    if (n > 0 && stations_ == 0) usedMs_ = millis();  // someone who may be about to open the page
    stations_ = n;
  }
  return stations_ > 0 && millis() - usedMs_ < AP_IDLE_MS;
}

void WifiSetup::loop() {
  const uint32_t now = millis();
  // The status alone is not enough: it stays "connected" when the router ends the
  // connection with reason "auth expire".
  const bool up = WiFi.status() == WL_CONNECTED && gotAddress_;

  if (trialPending_ && now - actionMs_ > REPLY_MS) {
    trialPending_ = false;
    WiFi.disconnect();
    startAttempt(trySsid_, tryPassword_);
    return;
  }
  if (apRestartPending_ && now - actionMs_ > REPLY_MS) {
    apRestartPending_ = false;
    // If it is about to stop, let the page finish. If it then has to stay on after all,
    // startAp() is called again and restarts it.
    if (apOn_ && !apStopPending_) startAp();
  }
  if (trialPending_) return;

  if (attempting_) {
    // Disconnecting takes a moment, in which the status and even a late message can still
    // be about the previous connection. With the same network and a new, wrong password
    // that would look like success, so the connection must also last.
    // (A name of 32 bytes comes back with the password stuck to it.)
    const bool joined = up && WiFi.SSID().substring(0, 32) == trySsid_;
    if (!joined) downMs_ = millis();
    if (joined && millis() - downMs_ > STABLE_MS) onJoined();
    else if (now - attemptMs_ > ATTEMPT_MS) onAttemptFailed();
    else if (!up && WiFi.status() != WL_IDLE_STATUS && now - joinMs_ > REJOIN_MS) {
      joinMs_ = now;
      WiFi.disconnect();
      WiFi.begin(trySsid_.c_str(), tryPassword_.length() ? tryPassword_.c_str() : nullptr);
    }
  } else if (connected_) {
    if (!up) {
      if (now - attemptMs_ > AP_LINGER_MS) trial_ = TRIAL_NONE;  // someone may still be waiting for the result
      startAttempt(ssid_, password_);
    }
  } else if (ssid_.length() && now - attemptMs_ > RETRY_MS && !apInUse() &&
             WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
    startAttempt(ssid_, password_);
  }

  // The AP must come up when it is needed, and never stay on next to your own WiFi.
  if (apWanted_ && !apOn_ && now - apTriedMs_ > AP_RETRY_MS) startAp();
  if (connected_ && apOn_ && !apStopPending_) stopApLater();
  // Not `now`: saving the network above took a moment, so apStopMs_ may be later.
  if (apStopPending_ && connected_ && millis() - apStopMs_ > AP_LINGER_MS) stopAp();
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
  o += ",\"apOld\":";      // still open with the previous password, until it stops
  o += apOn_ && apStopPending_ && apRunning_ != apPassword_ ? "true" : "false";
  o += ",\"apDefault\":";
  o += apPassword_ == DEFAULT_AP_PASSWORD ? "true" : "false";
  o += ",\"unsaved\":";
  o += unsaved_ ? "true" : "false";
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
  // The radio can't scan while it is joining a network. Don't pass off old results as new.
  if (start && (attempting_ || trialPending_)) return "{\"scanning\":false,\"failed\":true,\"busy\":true,\"networks\":[]}";
  if (start && n != WIFI_SCAN_RUNNING) {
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
