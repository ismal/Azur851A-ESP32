/*
  Azur851A-ESP32
  WiFi web remote for the Cambridge Audio Azur 851A integrated amplifier,
  using the rear-panel RS232 port (Azur 851A Serial Control Protocol V1.0).

  Board: "Waveshare ESP32-S3-Zero" (Espressif ESP32 Arduino core 3.3.6 or newer),
         Tools > USB CDC On Boot: Enabled.
  No extra libraries needed. Upload, join the WiFi network "CA851A" and choose
  your own network at http://192.168.4.1
  See README.md for wiring.
*/
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <Update.h>
#include <nvs_flash.h>

#include "config.h"
#include "Azur851A.h"
#include "VolumeControl.h"
#include "WifiSetup.h"
#include "webpage.h"

Azur851A amp;
VolumeControl volume(amp, VOLUME_LIMIT);
WifiSetup wifi;
WebServer server(80);
Preferences prefs;

// ---- Serial traffic log shown in the web UI ----
const uint32_t LOG_LINES = 40;
struct LogEntry {
  uint32_t ms;
  bool tx;
  char text[28];
};
LogEntry logBuf[LOG_LINES];
uint32_t logSeq = 0;  // entry with sequence number n lives at logBuf[(n - 1) % LOG_LINES]

// ---- Wrong passwords, see guessesFrom() ----
// The Arduino IDE declares every function above the first one in this file, so a type that
// is used in such a declaration must come before that.
struct Guesses {
  IPAddress from;
  bool update = false;  // the password for firmware updates, not the one of the access point
  uint8_t wrong = 0;  // 0 = not in use
  uint32_t lastMs = 0;
};

// What to answer to a request. 200 = it is allowed, or it worked.
struct Reply {
  int code;
  String text;
};

// ---- Onboard RGB status LED ----
//   yellow  connecting to WiFi        blue   access-point mode
//   orange  WiFi connection lost      red    no reply from the amp
//   green   amp link OK               cyan   flash on every message from the amp
//   white   BOOT button held (keep holding for a factory reset)
void setLed(uint8_t r, uint8_t g, uint8_t b) {
#ifdef RGB_BUILTIN
  static uint32_t current = 0xFFFFFFFF;
  const uint32_t rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  if (rgb == current) return;
  current = rgb;
  rgbLedWrite(RGB_BUILTIN, r * LED_BRIGHTNESS / 255, g * LED_BRIGHTNESS / 255, b * LED_BRIGHTNESS / 255);
#endif
}

void updateLed() {
  const uint32_t lastRx = amp.state().lastRxMs;
  const bool blink = (millis() / 250) % 2;
  if (digitalRead(RESET_BUTTON_PIN) == LOW) setLed(255, 255, 255);
  else if (wifi.apActive()) setLed(0, 0, 255);
  else if (wifi.reconnecting()) setLed(255, 80, 0);
  else if (wifi.connecting()) setLed(blink ? 255 : 0, blink ? 160 : 0, 0);
  else if (lastRx == 0 || amp.state().noReply) setLed(255, 0, 0);
  else if (millis() - lastRx < 80) setLed(0, 255, 255);
  else setLed(0, 255, 0);
}

void onAmpLog(bool tx, const char* line) {
  LogEntry& e = logBuf[logSeq % LOG_LINES];
  e.ms = millis();
  e.tx = tx;
  strlcpy(e.text, line, sizeof(e.text));
  logSeq++;
  Serial.printf("%s %s\n", tx ? ">>" : "<<", line);
}

String nameKey(int input) {
  return "in" + String(input);
}

bool storageFailed = false;  // something could not be saved in flash, shown in the web UI

void onAmpInputName(int input, const String& name) {
  if (prefs.putString(nameKey(input).c_str(), name) < name.length()) storageFailed = true;
}

// The amp has no "get input name" command, so names set from this UI are
// remembered in flash.
void loadInputNames() {
  for (int i = 1; i <= 8; i++) {
    String def = "Tape Mon";
    if (i <= 7) def = "Input " + String(i);
    amp.state().inputNames[i - 1] = prefs.getString(nameKey(i).c_str(), def);
  }
}

// ------------------------------------------------------------------- JSON

void jsonString(String& out, const String& s) {
  out += '"';
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20 || (uint8_t)c > 0x7E) {
      out += '?';
    } else {
      out += c;
    }
  }
  out += '"';
}

void jsonField(String& out, const char* key, long value) {
  out += '"';
  out += key;
  out += "\":";
  out += value;
  out += ',';
}

void jsonField(String& out, const char* key, const String& value) {
  out += '"';
  out += key;
  out += "\":";
  jsonString(out, value);
  out += ',';
}

String stateJson(uint32_t since) {
  const Azur851A::State& s = amp.state();
  const uint32_t now = millis();

  String o;
  o.reserve(3072);
  o += '{';
  jsonField(o, "power", s.power);
  jsonField(o, "mute", s.mute);
  int level;
  const bool certain = volume.currentLevel(level);
  jsonField(o, "volume", s.volume);                  // last reported by the amp
  jsonField(o, "volTarget", certain ? level : -1);   // including changes on their way, -1 = not certain
  jsonField(o, "ramp", s.volumeRamp);
  jsonField(o, "balance", s.balance);
  jsonField(o, "bass", s.bass);
  jsonField(o, "treble", s.treble);
  jsonField(o, "input", s.input);
  jsonField(o, "inputBalanced", s.inputBalanced);
  jsonField(o, "tape", s.tapeMonitor);
  jsonField(o, "lcd", s.lcd);
  jsonField(o, "speakers", s.speakers);
  jsonField(o, "headphones", s.headphones);
  jsonField(o, "abus", s.abusInput);
  jsonField(o, "direct", s.direct);
  jsonField(o, "sw", s.softwareVersion);
  jsonField(o, "proto", s.protocolVersion);

  o += "\"names\":[";
  for (int i = 0; i < 8; i++) {
    if (i) o += ',';
    jsonString(o, s.inputNames[i]);
  }
  o += "],";

  jsonField(o, "error", s.lastError);
  jsonField(o, "errorText", String(Azur851A::errorText(s.lastError)));
  jsonField(o, "errorAge", s.lastError ? (long)(now - s.lastErrorMs) : -1L);
  jsonField(o, "rxAge", s.lastRxMs ? (long)(now - s.lastRxMs) : -1L);
  jsonField(o, "noReply", s.noReply ? 1 : 0);
  jsonField(o, "volLimit", VOLUME_LIMIT);
  jsonField(o, "storeError", storageFailed || wifi.unsaved() ? 1 : 0);
  jsonField(o, "rssi", WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  jsonField(o, "update", strlen(OTA_PASSWORD) > 0 ? 1 : 0);
  jsonField(o, "built", String(__DATE__ " " __TIME__));
  jsonField(o, "uptime", (long)(now / 1000));
  jsonField(o, "seq", (long)logSeq);

  // Only send log lines the browser hasn't seen yet.
  o += "\"log\":[";
  if (since > logSeq) since = 0;  // ESP32 rebooted since the browser's last poll
  uint32_t oldest = logSeq > LOG_LINES ? logSeq - LOG_LINES : 0;
  if (since < oldest) since = oldest;
  for (uint32_t n = since + 1; n <= logSeq; n++) {
    const LogEntry& e = logBuf[(n - 1) % LOG_LINES];
    if (n > since + 1) o += ',';
    o += "{\"t\":";
    o += e.ms;
    o += ",\"x\":";
    o += e.tx ? 1 : 0;
    o += ",\"l\":";
    jsonString(o, String(e.text));
    o += '}';
  }
  o += "]}";
  return o;
}

// --------------------------------------------------------------- handlers

// Keeps other web sites from controlling the amp through a visitor's browser:
// their requests carry a foreign Origin, or reach us under a host name that isn't
// ours. Scripts such as curl and Home Assistant send no Origin and are not affected.
bool fromTrustedPage() {
  static const char* const SUFFIXES[] = { "", ".local", ".lan", ".home", ".home.arpa", ".internal", ".localdomain", ".fritz.box" };
  const String fullHost = server.hostHeader();
  String host = fullHost;
  const int colon = host.indexOf(':');
  if (colon >= 0) host.remove(colon);
  host.toLowerCase();

  IPAddress ip;
  bool ok = host.length() == 0 || ip.fromString(host);
  for (const char* suffix : SUFFIXES) ok = ok || host == String(HOSTNAME) + suffix;
  if (server.hasHeader("Origin") && server.header("Origin") != "http://" + fullHost) ok = false;
  return ok;
}

bool trustedRequest() {
  const bool ok = fromTrustedPage();
  if (ok) wifi.pageUsed();
  else server.send(403, "text/plain", "Open this page as http://" HOSTNAME ".local or by its IP address.");
  return ok;
}

void handleRoot() {
  if (!trustedRequest()) return;
  server.sendHeader("X-Frame-Options", "DENY");  // no clicks through an invisible frame on another web site
  server.sendHeader("Cache-Control", "no-store");  // or the browser may keep showing the page of an older version
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleState() {
  if (!trustedRequest()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", stateJson((uint32_t)server.arg("since").toInt()));
}

const uint8_t MAX_WRONG_PASSWORDS = 5;
const uint32_t PASSWORD_LOCK_MS = 60000;

// Range of "v" for the commands that need it. A missing or wrong value must not
// silently count as 0, which would mean standby, volume 0 and so on.
struct ValueRange { const char* command; int lo, hi; };
const ValueRange VALUE_RANGES[] = {
  { "power", 0, 1 },   { "mute", 0, 1 },    { "volume", 0, 96 },  { "volstep", -1, 1 },
  { "balance", 0, 16 }, { "bass", 0, 30 },  { "treble", 0, 30 },  { "input", 1, 7 },
  { "tape", 0, 1 },    { "lcd", 0, 2 },     { "speakers", 0, 2 }, { "direct", 0, 1 },
};

// Inputs 1 and 2 have a balanced and an unbalanced socket. Remember which one was
// used last, so that selecting the input again doesn't switch sockets.
bool balancedInput[2];

void loadBalancedInputs() {
  balancedInput[0] = prefs.getBool("bal1", false);
  balancedInput[1] = prefs.getBool("bal2", false);
}

void rememberBalancedInput(int input, bool balanced) {
  if (input > 2 || balancedInput[input - 1] == balanced) return;
  balancedInput[input - 1] = balanced;
  if (prefs.putBool(input == 1 ? "bal1" : "bal2", balanced) == 0) storageFailed = true;
}

// The same for Direct, which the amp keeps for each input but doesn't tell when asked
int8_t savedDirect[7];

String directKey(int input) { return "direct" + String(input); }

void loadDirect() {
  for (int i = 0; i < 7; i++) {
    const String key = directKey(i + 1);
    savedDirect[i] = prefs.isKey(key.c_str()) ? (int8_t)prefs.getBool(key.c_str(), false) : (int8_t)Azur851A::UNKNOWN;
    amp.state().inputDirect[i] = savedDirect[i];
  }
}

void saveDirect() {
  static uint32_t lastMs = 0;
  if (millis() - lastMs < 2000) return;  // not at every change, to spare the flash
  lastMs = millis();
  for (int i = 0; i < 7; i++) {
    const int8_t now = amp.state().inputDirect[i];
    if (now == Azur851A::UNKNOWN || now == savedDirect[i]) continue;
    savedDirect[i] = now;
    if (prefs.putBool(directKey(i + 1).c_str(), now == 1) == 0) storageFailed = true;
  }
}

// True if the text is a whole number from lo to hi, without anything around it.
bool wholeNumber(const String& text, int lo, int hi, int& number) {
  char* end;
  const long n = strtol(text.c_str(), &end, 10);
  if (text.length() == 0 || *end != '\0' || n < lo || n > hi) return false;
  number = n;
  return true;
}

void badRequest(const String& message) {
  server.send(400, "text/plain", message);
}

void handleCommand() {
  if (!trustedRequest()) return;
  const String c = server.arg("c");
  // A request can wait for seconds behind another connection. If the page gave up on it
  // meanwhile, it said so: don't surprise anyone by carrying it out after all.
  if (c != "volstop" && !server.client().connected()) return;
  int v = 0;
  for (const ValueRange& r : VALUE_RANGES) {
    if (c != r.command) continue;
    if (!wholeNumber(server.arg("v"), r.lo, r.hi, v)) return badRequest(c + ": v must be " + r.lo + " to " + r.hi);
  }

  bool queued = true;  // false = refused, too many commands waiting for the amp
  if (c == "power") queued = amp.setPower(v != 0);
  else if (c == "mute") queued = volume.setMute(v != 0);
  else if (c == "volume") {
    // "was" is the level the sender is changing from. If the volume has changed since,
    // for example at the amp itself, the new level could be a jump, or louder instead
    // of quieter: refuse it.
    if (server.hasArg("was")) {
      int was, level;
      if (!wholeNumber(server.arg("was"), 0, 96, was)) return badRequest("was must be 0 to 96");
      if (!volume.currentLevel(level) || level != was) {
        server.send(409, "text/plain", "The volume was just changed, try again.");
        return;
      }
      volume.setFrom(was, v);
    } else {
      queued = volume.set(v);
    }
  }
  else if (c == "volstep") {
    if (v == 0) return badRequest("volstep: v must be 1 or -1");
    volume.step(v);
  }
  else if (c == "volup" || c == "voldown" || c == "volhold" || c == "volstop") {
    // The id tells holds apart, so that one phone can't keep the hold of another going.
    int id = 0;
    if (server.hasArg("id") && !wholeNumber(server.arg("id"), 1, 2000000000, id)) return badRequest("id must be 1 to 2000000000");
    if (c == "volhold") volume.holdKeepAlive(id);
    else if (c == "volstop") volume.holdEnd(id);
    else volume.holdStart(c == "volup" ? 1 : -1, id);
  }
  else if (c == "balance") queued = amp.setBalance(v);
  else if (c == "balleft") queued = amp.balanceLeft();
  else if (c == "balright") queued = amp.balanceRight();
  else if (c == "bass") queued = amp.setBass(v);
  else if (c == "treble") queued = amp.setTreble(v);
  else if (c == "input") {
    int balanced = v <= 2 && balancedInput[v - 1];
    if (server.hasArg("b") && !wholeNumber(server.arg("b"), 0, 1, balanced)) return badRequest("b must be 0 or 1");
    queued = amp.selectInput(v, balanced);
  }
  else if (c == "inputup") queued = amp.inputUp();
  else if (c == "inputdown") queued = amp.inputDown();
  else if (c == "tape") queued = amp.setTapeMonitor(v != 0);
  else if (c == "lcd") queued = amp.setLcdBrightness(v);
  else if (c == "speakers") queued = amp.setSpeakers(v);
  else if (c == "direct") queued = amp.setDirect(v != 0);
  else if (c == "versions") queued = amp.requestVersions();
  else if (c == "name") {
    int input;
    String name = server.arg("n");
    name.trim();
    if (!wholeNumber(server.arg("i"), 1, 8, input)) return badRequest("i must be 1 to 8");
    if (!Azur851A::validInputName(name)) return badRequest("Name must be 1-8 plain characters (no ',' or '#').");
    queued = amp.setInputName(input, name);
    if (queued) onAmpInputName(input, name);
  }
  else if (c == "raw") {
    const char* error = volume.sendRaw(server.arg("s"));
    queued = error != VolumeControl::BUSY;
    if (error && queued) return badRequest(error);
  }
  else return badRequest("Unknown command");

  if (!queued) {
    server.send(503, "text/plain", "Too many commands waiting, try again.");
    return;
  }
  server.send(200, "text/plain", "OK");
}

// ---- WiFi setup and factory reset ----

// These requests change who can reach the device. Requiring a custom header stops
// other web sites from sending them through a visitor's browser.
bool fromOurPage() {
  if (!trustedRequest()) return false;
  if (server.hasHeader("X-Azur851A")) return true;
  server.send(403, "text/plain", "Missing X-Azur851A header");
  return false;
}

// Wrong passwords are counted per device, so that one that is guessing (or has an old
// password) doesn't keep the others out. Remembers the last few devices.
Guesses& guessesFrom(const IPAddress& address, bool update) {
  static Guesses list[8];
  Guesses* free = &list[0];
  for (Guesses& g : list) {
    if (g.wrong && g.from == address && g.update == update) return g;
    if (free->wrong && (!g.wrong || millis() - g.lastMs > millis() - free->lastMs)) free = &g;
  }
  free->from = address;
  free->update = update;
  free->wrong = 0;
  return *free;
}

// Judges a password that was sent, and counts the wrong ones.
Reply checkPassword(const String& key, bool right, bool update) {
  Guesses& guesses = guessesFrom(server.client().remoteIP(), update);
  if (guesses.wrong >= MAX_WRONG_PASSWORDS) {
    if (millis() - guesses.lastMs < PASSWORD_LOCK_MS) return { 429, "Too many wrong passwords. Wait a minute and try again." };
    guesses.wrong = 0;
  }
  if (right) {
    guesses.wrong = 0;
    return { 200, "OK" };
  }
  if (key.length() == 0) return { 401, update ? "This needs the update password." : "This needs the " AP_SSID " password." };
  guesses.wrong++;
  guesses.lastMs = millis();
  return { 401, "Wrong password." };
}

// The WiFi settings and the factory reset also need the password of the access point,
// so that not everyone on your network can lock you out.
bool unlocked() {
  if (!fromOurPage()) return false;
  if (!server.client().connected()) return false;  // the page gave up on it, see handleCommand()
  const String key = server.arg("key");
  const Reply reply = checkPassword(key, wifi.isApPassword(key), false);
  if (reply.code != 200) server.send(reply.code, "text/plain", reply.text);
  return reply.code == 200;
}

void sendResult(const char* error) {
  if (error) badRequest(error);
  else server.send(200, "text/plain", "OK");
}

void handleUnlock() {
  if (unlocked()) sendResult(nullptr);
}

void handleWifiState() {
  if (!trustedRequest()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", wifi.stateJson());
}

void handleWifiScan() {
  if (!unlocked()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", wifi.scanJson(server.arg("start") == "1"));
}

void handleWifiConnect() {
  if (unlocked()) sendResult(wifi.connectTo(server.arg("ssid"), server.arg("pass")));
}

void handleApPassword() {
  if (unlocked()) sendResult(wifi.setApPassword(server.arg("pass")));
}

// Erases everything stored in flash (WiFi network, access point password, input
// names). Settings inside the amplifier itself are not touched.
bool eraseSettings() {
  Serial.println("Factory reset");
  const bool wifiErased = wifi.forget();
  return prefs.clear() && wifiErased;
}

void restart() {
  amp.stopNow();
  delay(500);  // let the HTTP reply out
  ESP.restart();
}

void handleFactoryReset() {
  if (!unlocked()) return;
  if (!eraseSettings()) {
    server.send(500, "text/plain", "The settings could not be erased. Hold the BOOT button for 10 seconds instead.");
    return;
  }
  server.send(200, "text/plain", "OK");
  restart();
}

// ---- Firmware update from the web page ----

// Replacing the firmware needs OTA_PASSWORD, like an upload from the Arduino IDE. It comes in a
// header, because the file is the whole body of the request.
Reply mayUpdate() {
  if (!fromTrustedPage() || !server.hasHeader("X-Azur851A")) return { 403, "Use the web page of the ESP32 for this." };
  if (strlen(OTA_PASSWORD) == 0) return { 403, "Updates are off: there is no OTA_PASSWORD in secrets.h." };
  const String key = WebServer::urlDecode(server.header("X-Update-Key"));
  return checkPassword(key, key == OTA_PASSWORD, true);
}

// So that the page can say that the password is wrong before it sends the whole file.
void handleUpdateCheck() {
  const Reply reply = mayUpdate();
  server.send(reply.code, "text/plain", reply.text);
}

// Tells a program from the file for USB, which starts with the bootloader. That one looks valid
// to the updater, but the ESP32 would not start any more.
bool isProgram(const uint8_t* data, size_t size) {
  static const uint8_t APP_MARK[] = { 0x32, 0x54, 0xCD, 0xAB };
  return size >= 36 && data[0] == 0xE9 && memcmp(data + 32, APP_MARK, sizeof(APP_MARK)) == 0;
}

const char* const NO_UPDATE = "Send the firmware file as the body of the request.";
Reply updateReply = { 400, NO_UPDATE };  // sent when the whole file has been received

void updateFailed(int code, const String& text) {
  updateReply = { code, text };
  Update.abort();
}

// Called for every part of the file. The new firmware goes next to the running one, which stays in
// use until the new one is complete and checked.
void handleUpdateData() {
  if (server.header("Content-Type").startsWith("multipart/")) return;  // a form: there is no raw() then
  const HTTPRaw& raw = server.raw();
  if (raw.status == RAW_START) {
    updateReply = mayUpdate();
    if (updateReply.code != 200) return;
    volume.holdEnd(0);  // whoever is holding a volume button can't be heard now
    Serial.println("Firmware update");
    if (server.clientContentLength() <= 0) updateReply = { 400, NO_UPDATE };
    else if (!Update.begin(server.clientContentLength())) updateFailed(400, String("The update can't start: ") + Update.errorString());
  } else if (raw.status == RAW_WRITE) {
    // loop() doesn't run during an upload, so keep an eye on the volume from here.
    amp.loop();
    volume.loop();
    if (updateReply.code != 200) return;
    if (raw.totalSize == raw.currentSize && !isProgram(raw.buf, raw.currentSize)) updateFailed(400, "This is not a firmware file for updates.");
    else if (Update.write(const_cast<uint8_t*>(raw.buf), raw.currentSize) != raw.currentSize)
      updateFailed(500, String("The update failed: ") + Update.errorString());
  } else if (raw.status == RAW_END) {
    if (updateReply.code == 200 && !Update.end()) updateFailed(400, String("The new firmware was refused: ") + Update.errorString());
  } else {
    updateFailed(400, NO_UPDATE);  // the connection was lost, nobody gets this answer
  }
}

void handleUpdate() {
  const Reply reply = updateReply;
  updateReply = { 400, NO_UPDATE };
  server.send(reply.code, "text/plain", reply.text);
  if (reply.code == 200) restart();
}

// The BOOT button also erases the storage itself, in case that is what is broken.
void resetFromButton() {
  eraseSettings();
  WiFi.mode(WIFI_OFF);
  nvs_flash_deinit();
  if (nvs_flash_erase() != ESP_OK) Serial.println("Could not erase the storage");
  restart();
}

void checkResetButton() {
  static uint32_t pressedMs = 0;
  static bool pressed = false;
  if (digitalRead(RESET_BUTTON_PIN) == HIGH) {
    pressed = false;
  } else if (!pressed) {
    pressed = true;
    pressedMs = millis();
  } else if (millis() - pressedMs > RESET_HOLD_MS) {
    resetFromButton();
  }
}

// ------------------------------------------------------------------ setup

void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  // Native USB: don't stall when no PC is listening (e.g. powered from a charger).
  Serial.setTxTimeoutMs(0);
#endif
  delay(200);
  Serial.println("\nAzur 851A ESP32 remote");

  prefs.begin("azur851a", false);

  amp.onLog(onAmpLog);
  amp.onInputName(onAmpInputName);
  amp.begin(Serial1, AMP_RX_PIN, AMP_TX_PIN);
  amp.stopNow();  // in case a reset interrupted a volume change
  loadInputNames();
  loadBalancedInputs();
  loadDirect();
  amp.onInput(rememberBalancedInput);

  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
  wifi.begin();

  // Uploads over WiFi replace the whole firmware, so only allow them with a password.
  if (strlen(OTA_PASSWORD) > 0) {
    ArduinoOTA.setHostname(HOSTNAME);  // also starts mDNS
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.onStart([]() { amp.stopNow(); });  // loop() doesn't run during an upload
    ArduinoOTA.begin();
  } else {
    Serial.println("Uploads over WiFi are off: no OTA_PASSWORD in secrets.h");
    MDNS.begin(HOSTNAME);
  }
  MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/cmd", HTTP_POST, handleCommand);
  server.on("/api/wifi", HTTP_GET, handleWifiState);
  server.on("/api/wifi/scan", HTTP_POST, handleWifiScan);
  server.on("/api/wifi/unlock", HTTP_POST, handleUnlock);
  server.on("/api/wifi/connect", HTTP_POST, handleWifiConnect);
  server.on("/api/wifi/ap", HTTP_POST, handleApPassword);
  server.on("/api/factory-reset", HTTP_POST, handleFactoryReset);
  server.on("/api/update/check", HTTP_POST, handleUpdateCheck);
  server.on("/api/update", HTTP_POST, handleUpdate, handleUpdateData);
  static const char* headers[] = { "X-Azur851A", "Origin", "X-Update-Key", "Content-Type" };
  server.collectHeaders(headers, 4);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();

  amp.requestVersions();  // a reply confirms the RS232 link works
  Serial.println("Type raw commands here (e.g. #1,13,20) to send them to the amp.");
}

// ------------------------------------------------------------------- loop

// Lets you type frames like "#1,11,1" in the Arduino Serial Monitor.
void handleUsbSerial() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (line.length()) {
        if (const char* error = volume.sendRaw(line)) Serial.println(error);
      }
      line = "";
    } else if (line.length() < 32) {
      line += c;
    }
  }
}

void loop() {
  amp.loop();
  volume.loop();
  wifi.loop();
  server.handleClient();
  if (strlen(OTA_PASSWORD) > 0) ArduinoOTA.handle();
  handleUsbSerial();
  saveDirect();

  checkResetButton();
  updateLed();
}
