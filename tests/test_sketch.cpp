// Tests the web requests, by running the whole sketch with simulated hardware.
#include "testing.h"
#include <algorithm>
#include "sketch.inc"

std::vector<std::string> sent;  // what the amp received
bool ampAnswers = true;
int ampVolume = 30;

void ampReceives(const std::string& f) {
  if (f != "#2,02,") sent.push_back(f);
  if (!ampAnswers) return;
  if (f.rfind("#1,13,", 0) == 0) { ampVolume = atoi(f.c_str() + 6); Serial1.feed("#4,13," + f.substr(6) + "\r"); }
  else if (f == "#1,16,") Serial1.feed("#4,16," + std::to_string(ampVolume) + "\r");
  else if (f == "#1,01,1" || f == "#1,01," || f == "#1,02,1" || f == "#1,02,") Serial1.feed("#4," + f.substr(3) + "\r");
  else if (f == "#2,02,") Serial1.feed("#3,02,1.0\r");
}
void run(int ms) { for (int i = 0; i < ms; i++) { fakeMs++; WiFi.tick(); loop(); } }

int sender = 1;  // which device sends the requests
int request(const char* route, Fields args, Fields headers = {}, const char* host = "azur851a.local") {
  server.args = args; server.headers = headers; server.host = host; server.sender.ip.id = sender; server.code = 0; server.text = ""; server.replyHeaders.clear();
  server.routes.at(route)();
  return server.code;
}
int command(Fields args, const char* host = "azur851a.local", const char* origin = "") {
  return request("POST /api/cmd", args, { { "Origin", origin } }, host);
}
int admin(const char* route, Fields args) { return request(route, args, { { "X-Azur851A", "1" } }); }
std::string firstSent(Fields args) { sent.clear(); command(args); run(60); return sent.empty() ? "" : sent[0]; }
bool state(const char* text) { request("GET /api/state", {}); return server.text.find(text) != std::string::npos; }

void testWhoMayAsk() {
  Fields mute = { { "c", "mute" }, { "v", "1" } };
  for (const char* host : { "azur851a.local", "AZUR851A", "azur851a.local:80", "192.168.1.50", "azur851a.lan", "" }) CHECK(command(mute, host) == 200);
  CHECK(command(mute, "192.168.4.1", "http://192.168.4.1") == 200);
  CHECK(command(mute, "azur851a.local", "http://azur851a.local") == 200);
  run(3000); sent.clear();
  CHECK(command(mute, "azur851a.local", "http://evil.example") == 403);
  CHECK(command(mute, "azur851a.local", "null") == 403);
  CHECK(command(mute, "192.168.1.50", "http://192.168.1.5") == 403);
  for (const char* host : { "evil.example", "azur851a.evil.com", "1.2.3.4.evil.com" }) CHECK(command(mute, host) == 403);
  CHECK(request("GET /api/state", {}, {}, "evil.example") == 403); CHECK(request("GET /", {}, {}, "evil.example") == 403);
  run(200); CHECK(sent.empty());
}

// The same for the WiFi settings: a wrong password then doesn't count either
void testGaveUpOnSettings() {
  const std::string key = DEFAULT_AP_PASSWORD; const int restarts = ESP.restarts;
  server.sender.gone = true;
  CHECK(admin("POST /api/wifi/ap", { { "key", key }, { "pass", "my own password" } }) == 0); CHECK(wifi.isApPassword(DEFAULT_AP_PASSWORD));
  CHECK(admin("POST /api/wifi/connect", { { "key", key }, { "ssid", "Home" }, { "pass", "password1" } }) == 0);
  CHECK(admin("POST /api/factory-reset", { { "key", key } }) == 0); CHECK(ESP.restarts == restarts);
  for (int i = 0; i < 6; i++) admin("POST /api/wifi/unlock", { { "key", "wrong" } });
  server.sender.gone = false; CHECK(admin("POST /api/wifi/unlock", { { "key", key } }) == 200);
}

// The page gave up on a request that had to wait, and said so: don't carry it out after all, except a stop
void testGaveUp() {
  run(3000); sent.clear(); server.sender.gone = true;
  for (const char* c : { "mute", "power", "volstep" }) CHECK(command({ { "c", c }, { "v", "1" } }) == 0);
  CHECK(command({ { "c", "volup" }, { "id", "5" } }) == 0); run(1000); CHECK(sent.empty());
  server.sender.gone = false; CHECK(command({ { "c", "volup" }, { "id", "6" } }) == 200); run(400);
  server.sender.gone = true; command({ { "c", "volstop" }, { "id", "6" } }); server.sender.gone = false; run(100); sent.clear(); run(600); CHECK(sent.empty());
}

void testValues() {
  CHECK(request("GET /", {}) == 200); CHECK(server.replyHeaders["X-Frame-Options"] == "DENY");
  sent.clear();
  for (const char* c : { "power", "mute", "volume", "volstep", "balance", "bass", "treble", "input", "tape", "lcd", "speakers", "direct" }) {
    CHECK(command({ { "c", c } }) == 400);
    for (const char* v : { "", "x", "1x", "99", "-9", "1.5" }) CHECK(command({ { "c", c }, { "v", v } }) == 400);
  }
  CHECK(command({ { "c", "volstep" }, { "v", "0" } }) == 400);
  CHECK(command({ { "c", "input" }, { "v", "1" }, { "b", "yes" } }) == 400); CHECK(command({ { "c", "input" }, { "v", "1" }, { "b", "2" } }) == 400);
  for (const char* i : { "", "0", "9", "3x" }) CHECK(command({ { "c", "name" }, { "i", i }, { "n", "DAB" } }) == 400);
  for (const char* n : { "", "  ", "a,b", "#1", "ninechars" }) CHECK(command({ { "c", "name" }, { "i", "3" }, { "n", n } }) == 400);
  CHECK(command({ { "c", "raw" }, { "s", "#1,14," } }) == 400); CHECK(command({ { "c", "nope" } }) == 400); CHECK(command({}) == 400);
  run(200); CHECK(sent.empty());
  CHECK(command({ { "c", "name" }, { "i", "3" }, { "n", " DAB " } }) == 200); CHECK(state("\"DAB\"")); CHECK(flash.data["azur851a/in3"] == "DAB");
  run(500);
}

void testVolume() {
  // A tap works from what the amp said just now, in the same round of loop()
  CHECK(command({ { "c", "volume" }, { "v", "50" } }) == 200); run(150); CHECK(command({ { "c", "volstep" }, { "v", "-1" } }) == 200); int highest = 0;
  Serial1.feed("#4,13,10\r"); ampVolume = 10; for (int i = 0; i < 300; i++) { run(1); highest = std::max(highest, ampVolume); } CHECK(ampVolume == 9 && highest <= 10);
  CHECK(command({ { "c", "volume" }, { "v", "30" } }) == 200); run(300); CHECK(!state("\"volTarget\":-1"));
  // A change that starts from an old level is refused
  CHECK(command({ { "c", "volume" }, { "v", "31" }, { "was", "30" } }) == 200); run(300);
  Serial1.feed("#4,13,10\r"); ampVolume = 10; run(5);
  CHECK(command({ { "c", "volume" }, { "v", "32" }, { "was", "31" } }) == 409); CHECK(command({ { "c", "volume" }, { "v", "32" }, { "was", "x" } }) == 400);
  run(300); CHECK(ampVolume == 10);
  CHECK(command({ { "c", "volume" }, { "v", "11" }, { "was", "10" } }) == 200); run(300); CHECK(ampVolume == 11);
  // Not even a little louder when the sender meant quieter
  Serial1.feed("#4,13,47\r"); ampVolume = 47; run(5); CHECK(command({ { "c", "volume" }, { "v", "49" }, { "was", "50" } }) == 409);
  CHECK(command({ { "c", "volume" }, { "v", "40" } }) == 200); CHECK(state("\"volume\":47") && state("\"volTarget\":40")); run(300); CHECK(state("\"volume\":40"));
  // Holds of two phones
  CHECK(command({ { "c", "voldown" }, { "id", "x" } }) == 400); CHECK(command({ { "c", "voldown" }, { "id", "7" } }) == 200); run(300);
  CHECK(command({ { "c", "volstop" }, { "id", "8" } }) == 200); int at = ampVolume; run(300); CHECK(ampVolume < at);
  CHECK(command({ { "c", "volhold" }, { "id", "8" } }) == 200); run(600); at = ampVolume; run(500); CHECK(ampVolume == at);
  CHECK(command({ { "c", "volume" }, { "v", "96" } }) == 200); run(300); CHECK(ampVolume == VOLUME_LIMIT);
  // The amp stops answering
  ampAnswers = false; run(12000); CHECK(state("\"noReply\":1") && state("\"volTarget\":-1") && state("\"volume\":-1"));
  CHECK(command({ { "c", "volume" }, { "v", "59" }, { "was", "60" } }) == 409);
  ampAnswers = true; run(12000); CHECK(state("\"noReply\":0") && !state("\"volTarget\":-1"));
}

void testTooManyCommands() {
  int accepted = 0;
  for (int i = 0; i < 40; i++) accepted += command({ { "c", "inputup" } }) == 200;
  CHECK(accepted == 15); CHECK(command({ { "c", "volume" }, { "v", "20" } }) == 503);
  CHECK(command({ { "c", "raw" }, { "s", "#1,20,2" } }) == 503); CHECK(command({ { "c", "raw" }, { "s", "#1,13,20" } }) == 503); CHECK(command({ { "c", "raw" }, { "s", "#1,14," } }) == 400);
  CHECK(command({ { "c", "name" }, { "i", "4" }, { "n", "Tuner" } }) == 503); CHECK(!flash.data.count("azur851a/in4"));
  sent.clear(); run(2000); CHECK(sent.size() == 15);
}

void testBalancedInputs() {
  CHECK(firstSent({ { "c", "input" }, { "v", "1" } }) == "#1,01,"); CHECK(firstSent({ { "c", "input" }, { "v", "1" }, { "b", "1" } }) == "#1,01,1");
  CHECK(flash.data["azur851a/bal1"] == "1"); int writes = flash.writes;
  Serial1.feed("#4,03,\r"); run(5); CHECK(firstSent({ { "c", "input" }, { "v", "1" } }) == "#1,01,1"); CHECK(flash.writes == writes);
  CHECK(firstSent({ { "c", "input" }, { "v", "2" } }) == "#1,02,");
  Serial1.feed("#4,02,1\r#4,05,\r"); run(5); CHECK(firstSent({ { "c", "input" }, { "v", "2" } }) == "#1,02,1");
  CHECK(firstSent({ { "c", "input" }, { "v", "1" }, { "b", "0" } }) == "#1,01,"); CHECK(flash.data["azur851a/bal1"] == "0");
  CHECK(state("\"storeError\":0")); flash.broken = true; Serial1.feed("#4,01,1\r"); run(5); flash.broken = false; CHECK(state("\"storeError\":1"));
}

void testSettingsPassword() {
  const char* routes[] = { "POST /api/wifi/unlock", "POST /api/wifi/scan", "POST /api/wifi/connect", "POST /api/wifi/ap", "POST /api/factory-reset" };
  Fields fields = { { "ssid", "Evil" }, { "pass", "evilevil" }, { "start", "1" } };
  Fields wrong = fields; wrong["key"] = "not-the-password";
  Fields right = fields; right["key"] = DEFAULT_AP_PASSWORD;
  for (const char* route : routes) { CHECK(admin(route, fields) == 401); CHECK(request(route, right) == 403); }  // no password / no header
  CHECK(ESP.restarts == 0 && flash.data.count("azur851a/in3")); CHECK(!flash.data.count("net/appass")); CHECK(WiFi.scan != WIFI_SCAN_RUNNING);
  CHECK(admin("POST /api/wifi/unlock", right) == 200);
  // Guessing: after five wrong ones even the right one has to wait
  for (int i = 0; i < 5; i++) CHECK(admin(routes[i], wrong) == 401);
  CHECK(admin("POST /api/wifi/unlock", right) == 429);
  // Only for the device that did it, also when there are many of those
  sender = 2; CHECK(admin("POST /api/wifi/unlock", right) == 200);
  for (sender = 3; sender < 12; sender++) CHECK(admin("POST /api/wifi/unlock", wrong) == 401);
  CHECK(admin("POST /api/wifi/unlock", right) == 200); sender = 1; for (int i = 0; i < 5; i++) admin("POST /api/wifi/unlock", wrong);
  CHECK(admin("POST /api/wifi/unlock", right) == 429); run(61000); CHECK(admin("POST /api/wifi/unlock", right) == 200);
  CHECK(request("GET /api/wifi", {}) == 200); CHECK(server.text.find(DEFAULT_AP_PASSWORD) == std::string::npos);
  // A new password takes over at once
  CHECK(admin("POST /api/wifi/ap", { { "key", DEFAULT_AP_PASSWORD }, { "pass", "my own password" } }) == 200);
  CHECK(admin("POST /api/wifi/unlock", right) == 401); CHECK(admin("POST /api/wifi/unlock", { { "key", "my own password" } }) == 200);
}

void testFactoryReset() {
  Fields key = { { "key", "my own password" } };
  flash.broken = true; CHECK(admin("POST /api/factory-reset", key) == 500); CHECK(ESP.restarts == 0); flash.broken = false;
  CHECK(admin("POST /api/factory-reset", key) == 200); CHECK(ESP.restarts == 1); CHECK(flash.data.empty()); CHECK(sent.back() == "#1,16,");
  // The BOOT button works without any password, after 10 seconds
  flash.data["net/appass"] = "forgotten"; buttonLevel = LOW; run(9000); CHECK(ESP.restarts == 1); run(1500); buttonLevel = HIGH;
  CHECK(ESP.restarts >= 2 && flash.data.empty());
}

int main() {
  Serial1.sink = ampReceives;
  Serial1.out = "#1,1";  // a command that was cut off by a reset
  setup(); CHECK(!sent.empty() && sent.size() >= 2 && sent[1] == "#1,16,"); run(500);
  testWhoMayAsk();
  testGaveUp();
  testGaveUpOnSettings();
  testValues();
  testVolume();
  testTooManyCommands();
  testBalancedInputs();
  testSettingsPassword();
  testFactoryReset();
  return finish("web requests");
}
