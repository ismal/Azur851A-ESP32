// Tests the web requests, by running the whole sketch with simulated hardware.
#include "testing.h"
#include <algorithm>
const char* testOtaPassword = "ota p+ss%";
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
  CHECK(request("GET /", {}) == 200); CHECK(server.replyHeaders["X-Frame-Options"] == "DENY"); CHECK(server.replyHeaders["Cache-Control"] == "no-store");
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

void testDirectPerInput() {
  Serial1.feed("#4,03,\r#4,26,1\r"); run(2100); CHECK(state("\"direct\":1")); CHECK(flash.data["azur851a/direct3"] == "1");
  Serial1.feed("#4,04,\r"); run(5); CHECK(state("\"direct\":-1")); Serial1.feed("#4,26,0\r"); run(2100); CHECK(flash.data["azur851a/direct4"] == "0");
  int writes = flash.writes; Serial1.feed("#4,03,\r"); run(2100); CHECK(state("\"direct\":1")); CHECK(flash.writes == writes);
  // After a restart
  for (int8_t& d : amp.state().inputDirect) d = -1; loadDirect();
  Serial1.feed("#4,04,\r"); run(5); CHECK(state("\"direct\":0")); Serial1.feed("#4,03,\r"); run(5); CHECK(state("\"direct\":1")); CHECK(amp.state().inputDirect[6] == -1);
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

// ---- Firmware updates ----

std::string firmware(size_t size) {
  std::string f(size, 'x'); f[0] = (char)0xE9; f.replace(32, 4, "\x32\x54\xCD\xAB"); return f;
}
const Fields UPDATE = { { "X-Azur851A", "1" }, { "X-Update-Key", "ota%20p%2Bss%25" } };

// Sends a file like the real server does. lostAt: the connection is lost after that many bytes.
int upload(const std::string& file, Fields headers = UPDATE, size_t lostAt = std::string::npos, std::function<void()> meanwhile = {}) {
  const char* route = "POST /api/update";
  static HTTPRaw raw;
  server.args = {}; server.headers = headers; server.host = "azur851a.local"; server.sender.ip.id = sender; server.code = 0; server.text = "";
  server.bodySize = (int)file.size(); server.body = &raw; raw.status = RAW_START; raw.totalSize = raw.currentSize = 0;
  auto& data = server.dataRoutes.at(route); data();
  while (raw.totalSize < file.size()) {
    raw.currentSize = std::min(sizeof(raw.buf), file.size() - raw.totalSize);
    if (raw.totalSize + raw.currentSize > lostAt) { raw.currentSize = 0; raw.status = RAW_ABORTED; data(); server.body = nullptr; return 0; }
    memcpy(raw.buf, file.data() + raw.totalSize, raw.currentSize); raw.totalSize += raw.currentSize; raw.status = RAW_WRITE; fakeMs += 10;
    if (meanwhile) meanwhile();
    data();
  }
  raw.status = RAW_END; data(); server.body = nullptr; server.routes.at(route)();
  return server.code;
}
bool nothingInstalled() { return !Update.installed && Update.size == 0 && ESP.restarts == 0; }

void testUpdate() {
  run(61000); const std::string good = firmware(5000), key = "X-Update-Key", check = "POST /api/update/check";
  Fields wrong = UPDATE, none = UPDATE, foreign = UPDATE, noHeader = UPDATE; wrong[key] = "cambridge-audio"; none.erase(key); foreign["Origin"] = "http://evil.example"; noHeader.erase("X-Azur851A");
  CHECK(state("\"update\":1")); CHECK(state("\"built\":\"")); CHECK(server.text.find("ota p") == std::string::npos);
  // Who may do it
  CHECK(request(check.c_str(), {}, UPDATE) == 200); CHECK(request(check.c_str(), {}, none) == 401); CHECK(request(check.c_str(), {}, wrong) == 401); CHECK(request(check.c_str(), {}, noHeader) == 403);
  CHECK(request(check.c_str(), {}, UPDATE, "evil.example") == 403);
  CHECK(upload(good, foreign) == 403); CHECK(upload(good, noHeader) == 403); CHECK(upload(good, none) == 401); CHECK(upload(good, wrong) == 401);
  CHECK(Update.written.empty() && nothingInstalled());
  // Guessing. The password of the WiFi settings is another one, and doesn't start the count again.
  for (int i = 0; i < 5; i++) { upload(good, wrong); admin("POST /api/wifi/unlock", { { "key", DEFAULT_AP_PASSWORD } }); }
  CHECK(server.code == 200); CHECK(upload(good) == 429); CHECK(request(check.c_str(), {}, UPDATE) == 429); CHECK(Update.written.empty() && nothingInstalled());
  run(61000); CHECK(request(check.c_str(), {}, UPDATE) == 200);
  // Files that must not be installed
  std::string usb = firmware(5000); usb[32] = 0x50; CHECK(upload(usb) == 400); CHECK(nothingInstalled());  // the one for address 0x0
  CHECK(upload(std::string(5000, 'x')) == 400); CHECK(upload(firmware(5000).substr(0, 35)) == 400); CHECK(upload("") == 400); CHECK(nothingInstalled());
  CHECK(upload(firmware(1966081)) == 400); CHECK(server.text.find("Bad Size") != std::string::npos); CHECK(nothingInstalled());
  CHECK(upload(good.substr(0, 4000) + "damaged") == 400); CHECK(server.text.find("refused") != std::string::npos); CHECK(nothingInstalled());
  Update.broken = true; CHECK(upload(good) == 500); CHECK(server.text.find("Write Failed") != std::string::npos); Update.broken = false; CHECK(nothingInstalled());
  // A lost connection leaves nothing behind, and neither does a form
  CHECK(upload(good, UPDATE, 3000) == 0); CHECK(nothingInstalled());
  Fields form = UPDATE; form["Content-Type"] = "multipart/form-data; boundary=x"; server.headers = form; server.dataRoutes.at("POST /api/update")(); server.routes.at("POST /api/update")();
  CHECK(server.code == 400 && nothingInstalled());
  // A held button stops, the limit still works and the amp's reports are read during an upload
  CHECK(command({ { "c", "volume" }, { "v", "20" } }) == 200); run(500); CHECK(command({ { "c", "volup" }, { "id", "77" } }) == 200); run(200);
  const int at = ampVolume; int part = 0;
  CHECK(upload(good + std::string(600000, 'y') + "damaged", UPDATE, std::string::npos, [&] { if (++part == 200) { CHECK(ampVolume <= at + 1); ampVolume = 90; Serial1.feed("#4,13,90\r"); } }) == 400);
  CHECK(part > 400 && ampVolume <= VOLUME_LIMIT);
  // Without a password in secrets.h it is off, also for an empty one
  testOtaPassword = ""; Fields empty = UPDATE; empty[key] = ""; CHECK(upload(good, empty) == 403); CHECK(upload(good) == 403); CHECK(state("\"update\":0")); testOtaPassword = "ota p+ss%"; CHECK(nothingInstalled());
  // And a good one
  sent.clear(); CHECK(upload(good) == 200); CHECK(Update.installed && Update.written == good); CHECK(ESP.restarts == 1); CHECK(sent.back() == "#1,16,"); ESP.restarts = 0;
  // The next request doesn't get the answer to this one
  server.headers = form; server.routes.at("POST /api/update")(); CHECK(server.code == 400 && ESP.restarts == 0);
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
  testDirectPerInput();
  testUpdate();
  testSettingsPassword();
  testFactoryReset();
  return finish("web requests");
}
