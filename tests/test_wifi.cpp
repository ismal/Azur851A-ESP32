// Tests WifiSetup against a simulated radio and flash.
#include "testing.h"
#include "WifiSetup.h"
#include "config.h"

void run(WifiSetup& w, int seconds) {
  for (int i = 0; i < seconds * 100; i++) { fakeMs += 10; WiFi.tick(); w.loop(); }
}
bool says(WifiSetup& w, const char* text) { return w.stateJson().s.find(text) != std::string::npos; }
void fresh() { WiFi = Radio(); WiFi.air["Home"] = "homepass1"; flash = Flash(); }
// Starts without a network and joins Home; returns as soon as it is connected.
void setUpHome(WifiSetup& w) {
  w.begin(); run(w, 2); w.connectTo("Home", "homepass1");
  for (int i = 0; i < 2000 && !w.connected(); i++) { fakeMs += 10; WiFi.tick(); w.loop(); }
}

void testFirstStart() {
  fresh(); WifiSetup w; w.begin(); run(w, 2);
  CHECK(w.apActive() && WiFi.ap && WiFi.apPassword == DEFAULT_AP_PASSWORD); CHECK(WiFi.begins == 0); CHECK(!WiFi.sleeps); CHECK(says(w, "\"apDefault\":true"));
  WiFi.clients = 1;
  CHECK(!w.connectTo("Home", "wrongpass1")); CHECK(w.connectTo("Home", "homepass1") != nullptr); run(w, 25);
  CHECK(says(w, "\"trial\":\"failed\"") && says(w, "Check the password")); CHECK(!flash.data.count("net/sta")); CHECK(w.apActive());
  w.connectTo("Nope", "whatever1"); run(w, 25); CHECK(says(w, "Network not found"));
  CHECK(w.connectTo("Home", "short") != nullptr); CHECK(w.connectTo("", "homepass1") != nullptr); CHECK(w.setApPassword("short") != nullptr);
  CHECK(!w.setApPassword("new-ap-pass")); run(w, 2); CHECK(WiFi.ap && WiFi.apPassword == "new-ap-pass");
  CHECK(w.isApPassword("new-ap-pass") && !w.isApPassword(DEFAULT_AP_PASSWORD) && !w.isApPassword(""));
}

void testAccessPointAfterSetup() {
  // It stays on for a minute, so that the page can show the new address
  { fresh(); WifiSetup w; setUpHome(w); CHECK(w.connected() && w.apActive());
    run(w, 55); CHECK(w.apActive()); run(w, 10); CHECK(!w.apActive() && w.connected()); }
  // Changing its password in that minute doesn't cut the page off, or keep it on
  { fresh(); WifiSetup w; setUpHome(w); run(w, 5); w.setApPassword("new-ap-pass"); run(w, 5);
    CHECK(w.apActive() && WiFi.apPassword == DEFAULT_AP_PASSWORD);
    run(w, 60); CHECK(!w.apActive()); WiFi.air.clear(); run(w, 25); CHECK(w.apActive() && WiFi.apPassword == "new-ap-pass"); }
  // The home network disappears in that minute: it stays on, with the new password
  { fresh(); WifiSetup w; setUpHome(w); run(w, 20); w.setApPassword("new-ap-pass"); run(w, 5); WiFi.air.clear(); run(w, 100);
    CHECK(w.apActive() && WiFi.ap && WiFi.apPassword == "new-ap-pass"); }
  // The page can tell which password works, and doesn't report a success that is over
  { fresh(); WifiSetup w; setUpHome(w); CHECK(says(w, "\"trial\":\"ok\"") && says(w, "\"apOld\":false")); w.setApPassword("new-ap-pass"); run(w, 5);
    CHECK(says(w, "\"apOld\":true")); run(w, 70); CHECK(says(w, "\"apOld\":false")); WiFi.air.clear(); run(w, 40);
    CHECK(says(w, "\"trial\":\"\"") && says(w, "\"connected\":false") && says(w, "\"apOld\":false")); }
  // It could not be started: keep trying
  { fresh(); WiFi.apBroken = true; WifiSetup w; w.begin(); run(w, 12); CHECK(!w.apActive()); WiFi.apBroken = false; run(w, 6); CHECK(w.apActive()); }
  { fresh(); WiFi.apBroken = true; WifiSetup w; setUpHome(w); WiFi.apBroken = false; run(w, 30); CHECK(w.connected() && !w.apActive()); }
}

void testRemembering() {
  fresh(); { WifiSetup w; setUpHome(w); }
  CHECK(flash.data["net/sta"] == std::string("\x04") + "Homehomepass1");
  { WiFi = Radio(); WiFi.air["Home"] = "homepass1"; WifiSetup w; w.begin(); CHECK(!w.apActive() && w.connecting()); run(w, 5); CHECK(w.connected()); }
  // Switching to a network that doesn't work returns to the old one, also after a restart
  { WiFi = Radio(); WiFi.air["Home"] = "homepass1"; WifiSetup w; w.begin(); run(w, 5); w.connectTo("Nope", "whatever1"); run(w, 30);
    CHECK(w.connected() && WiFi.joined == "Home"); CHECK(says(w, "\"trialSsid\":\"Nope\"")); }
  // A wrong new password for the network it is on: the old connection doesn't count as success
  { fresh(); WifiSetup w; setUpHome(w); std::string before = flash.data["net/sta"]; w.connectTo("Home", "wrongpass1"); run(w, 2);
    CHECK(says(w, "\"trial\":\"running\"")); run(w, 25); CHECK(says(w, "\"trial\":\"failed\"")); CHECK(flash.data["net/sta"] == before); }
  // The same, while a message about the old connection comes in late
  for (int late = 400; late < 3000; late += late < 800 ? 10 : 200) { fresh(); WifiSetup w; setUpHome(w); std::string before = flash.data["net/sta"]; w.connectTo("Home", "wrongpass1");
    WiFi.lateAddress = fakeMs + late; run(w, 28); CHECK(says(w, "\"trial\":\"failed\"")); CHECK(flash.data["net/sta"] == before); }
  // Saving fails: works for now, tells the user, and keeps what was saved before
  { std::string before = flash.data["net/sta"]; WiFi = Radio(); WiFi.air["Home"] = "homepass1"; WiFi.air["Other"] = "otherpass"; WifiSetup w; w.begin(); run(w, 5);
    flash.broken = true; w.connectTo("Other", "otherpass"); run(w, 5); CHECK(w.connected() && says(w, "\"unsaved\":true") && w.unsaved());
    CHECK(flash.data["net/sta"] == before); CHECK(w.setApPassword("new-ap-pass") != nullptr); CHECK(!w.forget()); flash.broken = false; }
  // Damaged data counts as no network
  for (std::string bad : { std::string("\x09Home"), std::string("\x00Home", 5), std::string(120, 'x'), std::string("\x04") }) {
    fresh(); flash.data["net/sta"] = bad; WifiSetup w; w.begin(); CHECK(w.apActive()); }
  // After an update from the first version, which saved the name and password separately
  { fresh(); flash.data["net/ssid"] = "Home"; flash.data["net/pass"] = "homepass1"; flash.broken = true;
    { WifiSetup w; w.begin(); run(w, 5); CHECK(w.connected()); CHECK(flash.data.count("net/ssid") && flash.data.count("net/pass")); }
    flash.broken = false; WiFi.disconnect();
    { WifiSetup w; w.begin(); run(w, 5); CHECK(w.connected() && !w.apActive()); }
    CHECK(flash.data["net/sta"] == std::string("\x04") + "Homehomepass1"); CHECK(!flash.data.count("net/ssid") && !flash.data.count("net/pass"));
    WiFi.disconnect(); WifiSetup w; w.begin(); run(w, 5); CHECK(w.connected()); }
  // Open network, and a full-length name and password
  { fresh(); WiFi.air["Open"] = ""; { WifiSetup w; w.begin(); w.connectTo("Open", ""); run(w, 10); CHECK(w.connected()); }
    WiFi.disconnect(); WifiSetup w; w.begin(); run(w, 5); CHECK(w.connected() && WiFi.joined == "Open"); }
  { fresh(); std::string name(32, 'n'), key(64, 'a'); WiFi.air[name] = key; { WifiSetup w; w.begin(); CHECK(!w.connectTo(name, key)); run(w, 10); }
    WiFi.disconnect(); WifiSetup w; w.begin(); run(w, 5); CHECK(w.connected()); }
  { WifiSetup w; w.begin(); CHECK(w.forget()); CHECK(flash.data.empty()); }
}

void testReconnecting() {
  fresh(); WifiSetup w; setUpHome(w); run(w, 65);
  // The router restarts, which takes three minutes
  WiFi.air.erase("Home"); run(w, 10); CHECK(w.reconnecting()); run(w, 20); CHECK(w.apActive()); run(w, 150);
  WiFi.air["Home"] = "homepass1"; run(w, 60); CHECK(w.connected() && !w.apActive());
  // Someone using the access point is not disturbed by new attempts
  WiFi.air.erase("Home"); run(w, 30); WiFi.clients = 1; run(w, 25); int before = WiFi.begins; run(w, 120); CHECK(WiFi.begins == before);
  // The router ends the connection in a way that leaves the status at "connected"
  { fresh(); WifiSetup w; setUpHome(w); run(w, 70); const int before = WiFi.begins; WiFi.authExpired(); run(w, 1); CHECK(WiFi.begins == before + 1); run(w, 8); CHECK(w.connected()); }
  // After a power cut the router starts later. A phone that joined the access point by itself doesn't
  // keep this device off the network, but someone who is using the page is left alone.
  for (bool using_ : { false, true }) { fresh(); { WifiSetup w; setUpHome(w); } WiFi = Radio(); WifiSetup w; w.begin(); run(w, 25); CHECK(w.apActive()); WiFi.clients = 1; run(w, 5);
    WiFi.air["Home"] = "homepass1"; const int before = WiFi.begins; for (int i = 0; i < 280; i++) { run(w, 1); if (using_) w.pageUsed(); } CHECK(WiFi.begins == before);
    for (int i = 0; i < 120; i++) { run(w, 1); if (using_) w.pageUsed(); } CHECK(w.connected() == !using_);
    WiFi.clients = 0; run(w, 60); CHECK(w.connected()); }
  // Two phones, one of which leaves and comes back all the time
  { fresh(); { WifiSetup w; setUpHome(w); } WiFi = Radio(); WifiSetup w; w.begin(); run(w, 25); WiFi.clients = 1; run(w, 5); WiFi.air["Home"] = "homepass1";
    for (int s = 0; s < 500; s++) { WiFi.clients = s % 120 < 100 ? 2 : 1; run(w, 1); } CHECK(w.connected()); }
  // Someone who just joined the access point is left alone, also when a phone was on it in an earlier outage
  { fresh(); WifiSetup w; setUpHome(w); run(w, 70); WiFi.air.clear(); run(w, 25); WiFi.clients = 1; run(w, 290); WiFi.air["Home"] = "homepass1"; run(w, 100); CHECK(w.connected());
    WiFi.clients = 0; WiFi.air.clear(); run(w, 22); CHECK(w.apActive()); WiFi.clients = 1; const int before = WiFi.begins; run(w, 100); CHECK(WiFi.begins == before); }
  // A wrong network chosen within a minute after the setup: straight back to the one that works
  { fresh(); WifiSetup w; setUpHome(w); run(w, 5); CHECK(w.apActive()); w.connectTo("Nope", "whatever1"); run(w, 30); CHECK(w.connected() && WiFi.joined == "Home"); }
  { fresh(); WifiSetup w; WiFi.clients = 1; setUpHome(w); run(w, 5); w.pageUsed(); w.connectTo("Nope", "whatever1"); run(w, 30); CHECK(!w.connected() && w.apActive()); }  // but not under the hands of someone on the access point
  // The phone drops off while a wrong password is tried: the access point stays long enough to see what went wrong
  { fresh(); WifiSetup w; WiFi.clients = 1; setUpHome(w); run(w, 5); w.pageUsed(); w.connectTo("Nope", "whatever1"); run(w, 15); WiFi.clients = 0; run(w, 15);
    CHECK(w.connected() && w.apActive()); WiFi.clients = 1; run(w, 20); CHECK(w.apActive()); run(w, 60); CHECK(!w.apActive()); }
  // An old failure is not shown again in a later outage
  { fresh(); WifiSetup w; setUpHome(w); run(w, 70); w.connectTo("Nope", "whatever1"); run(w, 30); CHECK(w.connected()); CHECK(says(w, "\"trial\":\"failed\"")); run(w, 3600);
    WiFi.air.clear(); run(w, 40); CHECK(w.apActive()); CHECK(says(w, "\"trial\":\"\"")); }
  // The connection drops right after a change: the result and the access point stay for whoever waits for it
  for (bool works : { true, false }) { fresh(); WifiSetup w; setUpHome(w); if (!works) { run(w, 70); w.connectTo("Nope", "whatever1"); run(w, 5); for (int i = 0; i < 40 && !w.connected(); i++) run(w, 1); }
    WiFi.air.clear(); run(w, 2); WiFi.air["Home"] = "homepass1"; run(w, 12); CHECK(w.connected()); CHECK(says(w, works ? "\"trial\":\"ok\"" : "\"trial\":\"failed\"")); CHECK(w.apActive() == works); run(w, 70); CHECK(!w.apActive()); }
  // It worked, but the network is gone for good: don't go on saying that it worked
  { fresh(); WifiSetup w; setUpHome(w); WiFi.air.clear(); run(w, 40); CHECK(says(w, "\"trial\":\"\"")); CHECK(w.apActive()); }
  // Moved house: the old network isn't there, and the password of the new one is mistyped
  for (bool early : { true, false }) { fresh(); { WifiSetup w; setUpHome(w); } WiFi = Radio(); WiFi.rejectsEarly = early; WiFi.air["New"] = "newpass12"; WifiSetup w; w.begin(); run(w, 25); CHECK(w.apActive());
    w.connectTo("New", "newpass13"); run(w, 25); CHECK(says(w, "Check the password")); w.connectTo("Nwe", "newpass12"); for (int i = 0; i < 2500; i++) { fakeMs += 10; WiFi.tick(); WiFi.lost(WIFI_REASON_ASSOC_LEAVE); w.loop(); } CHECK(says(w, "Network not found"));
    WiFi.hangs = true; w.connectTo("New", "newpass12"); run(w, 25); CHECK(says(w, "Check the password")); }
  // The clock wraps around
  uint32_t ms = fakeMs; fresh(); WiFi.air.clear(); fakeMs = 0xFFFFFFFF - 5000; flash.data["net/sta"] = std::string("\x04") + "Homehomepass1";
  WifiSetup w2; w2.begin(); run(w2, 30); CHECK(w2.apActive()); WiFi.air["Home"] = "homepass1"; run(w2, 60); CHECK(w2.connected()); fakeMs = ms;
}

void testNetworkNames() {
  // No old results while the radio is busy joining
  { fresh(); WifiSetup w; w.begin(); WiFi.scan = 1; WiFi.found = "Old"; w.connectTo("Home", "homepass1"); CHECK(w.scanJson(true).s.find("\"busy\":true") != std::string::npos);
    CHECK(w.scanJson(true).s.find("Old") == std::string::npos); }
  fresh(); WifiSetup w; w.begin(); WiFi.scan = 1;
  WiFi.found = "a\"b\\c\x01\xc3\xa9"; CHECK(w.scanJson(false).s.find("\"s\":\"a\\\"b\\\\c\\u0001\xc3\xa9\"") != std::string::npos);
}

int main() {
  testFirstStart();
  testAccessPointAfterSetup();
  testRemembering();
  testReconnecting();
  testNetworkNames();
  return finish("WiFi setup");
}
