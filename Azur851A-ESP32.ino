/*
  Azur851A-ESP32
  WiFi web remote for the Cambridge Audio Azur 851A integrated amplifier,
  using the rear-panel RS232 port (Azur 851A Serial Control Protocol V1.0).

  Board: "Waveshare ESP32-S3-Zero" (Espressif ESP32 Arduino core 3.x),
         Tools > USB CDC On Boot: Enabled.
  No extra libraries needed. Edit config.h, then upload.
  See README.md for wiring.
*/
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>

#include "config.h"
#include "Azur851A.h"
#include "webpage.h"

Azur851A amp;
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

// ---- Volume ramp watchdog ----
// Volume Up/Down make the amp ramp until it receives Volume Stop. The browser
// sends keep-alives while the button is held; if they stop arriving (released
// finger lost, WiFi drop, tab closed) the ramp is stopped here.
const uint32_t RAMP_KEEPALIVE_MS = 700;
bool rampActive = false;
uint32_t rampDeadline = 0;

// ---- Onboard RGB status LED ----
//   yellow  connecting to WiFi        blue   access-point mode
//   orange  WiFi connection lost      red    nothing received from the amp yet
//   green   amp link OK               cyan   flash on every message from the amp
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
  if (WiFi.getMode() == WIFI_AP) setLed(0, 0, 255);
  else if (WiFi.status() != WL_CONNECTED) setLed(255, 80, 0);
  else if (lastRx == 0) setLed(255, 0, 0);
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

void onAmpInputName(int input, const String& name) {
  prefs.putString(nameKey(input).c_str(), name);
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
  jsonField(o, "volume", s.volume);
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
  jsonField(o, "volLimit", VOLUME_LIMIT);
  jsonField(o, "rssi", WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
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

void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleState() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", stateJson((uint32_t)server.arg("since").toInt()));
}

void startRamp(bool up) {
  if (up) {
    const int vol = amp.state().volume;
    if (vol >= VOLUME_LIMIT) return;
    amp.volumeUp();
  } else {
    amp.volumeDown();
  }
  rampActive = true;
  rampDeadline = millis() + RAMP_KEEPALIVE_MS;
}

void handleCommand() {
  const String c = server.arg("c");
  const int v = server.arg("v").toInt();
  const Azur851A::State& s = amp.state();

  if (c == "power") amp.setPower(v != 0);
  else if (c == "mute") amp.setMute(v != 0);
  else if (c == "volume") amp.setVolume(min(v, VOLUME_LIMIT));
  else if (c == "volstep") {
    if (s.volume >= 0) {
      amp.setVolume(constrain(s.volume + v, 0, VOLUME_LIMIT));
    } else if (v > 0) {  // level unknown: nudge it; the amp then reports the level
      amp.volumeUp();
      amp.volumeStop();
    } else {
      amp.volumeDown();
      amp.volumeStop();
    }
  }
  else if (c == "volup") startRamp(true);
  else if (c == "voldown") startRamp(false);
  else if (c == "volhold") {
    if (rampActive) rampDeadline = millis() + RAMP_KEEPALIVE_MS;
  }
  else if (c == "volstop") {
    amp.volumeStop();
    rampActive = false;
  }
  else if (c == "balance") amp.setBalance(v);
  else if (c == "balleft") amp.balanceLeft();
  else if (c == "balright") amp.balanceRight();
  else if (c == "bass") amp.setBass(v);
  else if (c == "treble") amp.setTreble(v);
  else if (c == "input") amp.selectInput(v, server.arg("b") == "1");
  else if (c == "inputup") amp.inputUp();
  else if (c == "inputdown") amp.inputDown();
  else if (c == "tape") amp.setTapeMonitor(v != 0);
  else if (c == "lcd") amp.setLcdBrightness(v);
  else if (c == "speakers") amp.setSpeakers(v);
  else if (c == "direct") amp.setDirect(v != 0);
  else if (c == "versions") amp.requestVersions();
  else if (c == "name") {
    const int input = server.arg("i").toInt();
    String name = server.arg("n");
    name.trim();
    if (!amp.setInputName(input, name)) {
      server.send(400, "text/plain", "Name must be 1-8 plain characters (no ',' or '#').");
      return;
    }
    onAmpInputName(input, name);
  }
  else if (c == "raw") amp.sendRaw(server.arg("s"));
  else {
    server.send(400, "text/plain", "Unknown command");
    return;
  }
  server.send(200, "text/plain", "OK");
}

// ------------------------------------------------------------------ setup

void setupWiFi() {
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Connecting to WiFi '%s'", WIFI_SSID);

  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    setLed((millis() / 250) % 2 ? 255 : 0, (millis() / 250) % 2 ? 160 : 0, 0);
    delay(250);
    Serial.print('.');
  }

  if (WiFi.status() == WL_CONNECTED) {
    WiFi.setAutoReconnect(true);
    Serial.printf("\nConnected. Open http://%s or http://%s.local\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    Serial.printf("\nWiFi failed. Join '%s' (password '%s') and open http://%s\n",
                  AP_SSID, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
  }
}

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
  loadInputNames();

  setupWiFi();

  ArduinoOTA.setHostname(HOSTNAME);  // also starts mDNS
  if (strlen(OTA_PASSWORD) > 0) ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.begin();
  MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/cmd", HTTP_POST, handleCommand);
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
      if (line.length()) amp.sendRaw(line);
      line = "";
    } else if (line.length() < 32) {
      line += c;
    }
  }
}

void enforceVolumeLimit() {
  static uint32_t lastFix = 0;
  const Azur851A::State& s = amp.state();
  if (VOLUME_LIMIT < 96 && s.volume > VOLUME_LIMIT && millis() - lastFix > 1000) {
    lastFix = millis();
    amp.volumeStop();
    amp.setVolume(VOLUME_LIMIT);
  }
}

void loop() {
  amp.loop();
  server.handleClient();
  ArduinoOTA.handle();
  handleUsbSerial();

  if (rampActive && (int32_t)(millis() - rampDeadline) > 0) {
    amp.volumeStop();
    rampActive = false;
  }
  enforceVolumeLimit();
  updateLed();
}
