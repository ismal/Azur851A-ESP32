// The volume must never run away or jump up, whatever fails. Tests VolumeControl and
// the amp driver against a simulated 851A.
#include "testing.h"
#include "VolumeControl.h"
#include <algorithm>
#include <deque>
#include <map>
#include <random>

// Like the real amp, it keeps raising the volume after Volume Up until Volume Stop.
struct Amp {
  HardwareSerial port;
  int volume = 30, ramp = 0, highest = 0, volumeUps = 0;
  bool unplugged = false;      // nothing gets through, in either direction
  bool muted = false;
  bool mutedReplies = false;   // commands arrive, replies are lost
  bool instantDown = false;    // Volume Down moves it a step at once, not only after a while
  int msPerStep = 0;           // "go to level" moves gradually, 0 = jumps
  bool passing = false;        // and reports the levels on the way
  int target = -1;
  bool deaf = false;           // answers questions, but ignores all commands
  bool silentAtZero = false;   // says nothing about Volume Down when it can't go lower
  bool tellsStart = true;      // reports that the volume starts going down
  bool stopReplies = true;     // answers Volume Stop with its level
  bool rampReports = false;    // reports every level while ramping
  int losesFrames = 0;         // number of commands that get lost
  int losesStops = 0;          // the same, only of Volume Stops
  std::vector<std::string> got;
  uint32_t rampMs = 0;
  int replyDelay = 0;          // ms
  std::deque<std::pair<uint32_t, std::string>> replies;
  std::function<void(int)> onSet;  // called before a "go to level" is carried out

  // At 9600 baud a character takes about a millisecond, in both directions. Otherwise everything arrives at once.
  bool lineSpeed = false;
  uint32_t commandMs = 0, replyMs = 0;  // when the last one has arrived
  std::deque<std::pair<uint32_t, std::string>> commands;

  static bool realistic;       // the default for instantDown and lineSpeed, see main()
  Amp() {
    instantDown = lineSpeed = realistic; commandMs = replyMs = fakeMs;
    port.sink = [this](std::string f) {
      if (!lineSpeed) return receive(f);
      commandMs = later(commandMs, fakeMs) + (uint32_t)f.size() + 1;
      commands.push_back({ commandMs, f });
    };
  }
  int travelMs() const { return lineSpeed ? 20 : 0; }  // a command on its way can't be called back, and a report may have to wait for another
  static uint32_t later(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0 ? a : b; }
  static bool due(uint32_t at) { return (int32_t)(fakeMs - at) >= 0; }

  void say(const char* format, int value = 0) {
    char line[32];
    snprintf(line, sizeof(line), format, value);
    if (unplugged || mutedReplies) return;
    if (lineSpeed) {
      replyMs = later(replyMs, fakeMs + replyDelay);
      for (const char* c = line; *c; c++) replies.push_back({ ++replyMs, std::string(1, *c) });
    }
    else if (replyDelay) replies.push_back({ fakeMs + replyDelay, line });
    else port.feed(line);
  }
  void turnKnob(int level) { target = -1; volume = level; say("#4,13,%02d\r", level); }

  void receive(const std::string& f) {
    if (unplugged) return;
    if (f != "#2,02,") got.push_back(f);
    if (deaf && f.rfind("#1,", 0) == 0) return;
    if (losesFrames > 0) { losesFrames--; return; }
    if (losesStops > 0 && f == "#1,16,") { losesStops--; return; }
    if (f.rfind("#1,13,", 0) == 0) { if (onSet) onSet(atoi(f.c_str() + 6)); ramp = 0; target = atoi(f.c_str() + 6); rampMs = fakeMs;
      if (!msPerStep || target == volume) { volume = target; target = -1; say("#4,13,%02d\r", volume); } }
    else if (f == "#1,14,") { ramp = 1; volumeUps++; say("#4,14,\r"); }
    else if (f == "#1,15,") { target = -1; if (silentAtZero && volume == 0) return; ramp = -1; rampMs = fakeMs; if (instantDown && volume > 0) volume--; if (tellsStart) say("#4,15,\r"); }
    else if (f == "#1,16,") { bool was = ramp != 0 || target >= 0; ramp = 0; target = -1; if (was || stopReplies) say("#4,16,%02d\r", volume); }
    else if (f == "#1,12,0" || f == "#1,12,1") { muted = f == "#1,12,0"; say("#4,12,%d\r", muted); }  // the reply is the other way round
    else if (f == "#2,02,") say("#3,02,1.0\r");
  }
  void tick() {
    while (!commands.empty() && due(commands.front().first)) { const std::string f = commands.front().second; commands.pop_front(); receive(f); }
    while (!replies.empty() && due(replies.front().first)) { port.feed(replies.front().second); replies.pop_front(); }
    if (target >= 0 && fakeMs - rampMs >= (uint32_t)msPerStep) {
      rampMs = fakeMs;
      volume += target > volume ? 1 : -1;
      const bool there = volume == target;
      if (there) target = -1;
      if (there || passing) say("#4,13,%02d\r", volume);
    }
    if (ramp && fakeMs - rampMs >= 50) {
      rampMs = fakeMs;
      volume = constrain(volume + ramp, 0, 96);
      if (rampReports) say("#4,13,%02d\r", volume);
    }
    if (volume > highest) highest = volume;
  }
};

bool Amp::realistic = false;

struct Rig {
  Amp amp;
  Azur851A driver;
  VolumeControl control;
  Rig(int limit = 96, int level = 30) : control(driver, limit) { amp.volume = level; driver.begin(amp.port, 1, 2); }

  void run(int ms, bool loopBlocked = false) {
    for (int i = 0; i < ms; i++) {
      fakeMs++;
      amp.tick();
      if (!loopBlocked) { driver.loop(); control.loop(); }
    }
  }
  // Lets the driver find out the volume, then starts counting afresh.
  void learn() { driver.volumeStop(); run(200); amp.highest = amp.volume; amp.got.clear(); }
  void hold(int direction, int ms) {
    control.holdStart(direction);
    for (int i = 0; i < ms; i += 250) { run(250); control.holdKeepAlive(); }
  }
  int known() { int level; return control.currentLevel(level) ? level : -1; }
};

void testTapsAndHolds() {
  { Rig r; r.learn();
    for (int i = 0; i < 3; i++) r.control.step(1);
    r.run(500); CHECK(r.amp.volume == 33);
    r.control.step(-1); r.run(300); CHECK(r.amp.volume == 32);
    r.control.step(50); r.run(300); CHECK(r.amp.volume == 33);
    r.control.step(0); r.run(300); CHECK(r.amp.volume == 33); }
  { Rig r; r.learn(); r.hold(1, 1500);
    int at = r.amp.volume; CHECK(at >= 38 && at <= 42);
    r.control.holdEnd(); r.run(3000); CHECK(r.amp.volume <= at + 1);
    r.hold(-1, 1000); CHECK(r.amp.volume < at); CHECK(r.amp.volumeUps == 0); }
  // Phone vanishes during a hold
  { Rig r; r.learn(); r.hold(1, 500); int at = r.amp.volume; r.run(10000); CHECK(r.amp.volume <= at + 5); }
  // Keep-alives that never stop
  { Rig r; r.learn(); r.hold(1, 60000); CHECK(r.amp.highest == 60); }
  // ESP32 busy, or dead, during a hold
  { Rig r; r.learn(); r.hold(1, 500); int at = r.amp.volume;
    r.run(10000, true); CHECK(r.amp.volume == at); r.run(2000); CHECK(r.amp.volume <= at + 1); }
  { Rig r; r.learn(); r.hold(1, 500); int at = r.amp.volume; r.run(30000, true); CHECK(r.amp.volume == at); }
  // Clock wraps around during a hold
  { uint32_t before = fakeMs; fakeMs = 0xFFFFFFFF - 900;
    Rig r; r.learn(); r.hold(1, 1500); r.control.holdEnd();
    int at = r.amp.volume; CHECK(at >= 38 && at <= 42); r.run(3000); CHECK(r.amp.volume <= at + 1); fakeMs = before; }
}

void testLostConnection() {
  // Replies are lost during a hold: stop, and forget the level
  { Rig r; r.learn(); r.hold(1, 500); r.amp.mutedReplies = true; int at = r.amp.volume;
    r.hold(1, 5000); CHECK(r.amp.volume <= at + 4); CHECK(r.driver.state().volume == -1); }
  // The cable is out while someone turns the amp down from 55 to 10, then - is pressed
  // The amp may come back in another state, so on and muted are forgotten, but not that it was in standby
  for (int power : { 0, 1 }) { Rig r; r.learn(); r.amp.say("#4,11,%d\r", power); r.amp.say("#4,12,%d\r", 1); r.run(30); CHECK(r.driver.state().power == power && r.driver.state().mute == 1);
    r.amp.unplugged = true; r.run(15000); CHECK(r.driver.state().noReply); CHECK(r.driver.state().power == (power ? -1 : 0)); CHECK(r.driver.state().mute == -1); }
  for (int outage : { 9000, 30000, 600000 }) {
    Rig r(96, 55); r.learn(); CHECK(r.known() == 55);
    r.amp.unplugged = true; r.amp.volume = r.amp.highest = 10; r.run(outage); CHECK(r.known() == -1);
    r.amp.unplugged = false; r.control.step(-1); r.run(3000);
    CHECK(r.amp.volume <= 10 && r.amp.volume >= 8); CHECK(r.amp.highest == 10); }
  // The same, with an unrelated command during the outage
  { Rig r(96, 55); r.learn(); r.amp.unplugged = true; r.amp.volume = r.amp.highest = 10;
    r.driver.setMute(true); r.run(6000); CHECK(r.driver.state().noReply);
    r.amp.unplugged = false; r.control.step(-1); r.run(3000); CHECK(r.amp.highest == 10); }
  // Tapping again and again on a dead cable must not build up a level
  { Rig r; r.learn(); r.amp.unplugged = true;
    for (int i = 0; i < 20; i++) { r.control.step(1); r.run(400); }
    r.amp.unplugged = false; r.amp.volume = r.amp.highest = 10; r.run(200); r.control.step(1); r.run(3000);
    CHECK(r.amp.highest <= 13); }
  // The level comes back by itself after the cable is back
  { Rig r; r.learn(); r.amp.unplugged = true; r.run(20000); r.amp.volume = 12; r.amp.unplugged = false; r.run(8000);
    CHECK(!r.driver.state().noReply); CHECK(r.known() == 12); }
  // A quiet amp that answers is not mistaken for a lost one, also when one reply is lost
  { Rig r; r.learn(); r.run(600000); CHECK(r.known() == 30); CHECK(!r.driver.state().noReply);
    r.amp.losesFrames = 1; r.run(20000); CHECK(r.known() == 30); }
}

void testChangesElsewhere() {
  // Requested 55, that reply got lost, someone turns the amp down to 10, then - is pressed
  { Rig r; r.learn(); r.amp.mutedReplies = true; r.control.set(55); r.run(100);
    r.amp.mutedReplies = false; r.amp.turnKnob(10); r.amp.highest = 10; r.run(200);
    r.control.step(-1); r.run(3000); CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  { Rig r; r.learn(); r.control.set(55); r.run(100); r.amp.turnKnob(10); r.run(50);
    r.control.step(-1); r.run(500); CHECK(r.amp.volume == 9); }
  // The amp passes through the levels in between on its way down: - still goes lower
  { Rig r(96, 55); r.learn(); r.amp.mutedReplies = true; r.control.set(10); r.run(100); r.amp.mutedReplies = false;
    r.amp.say("#4,13,54\r"); r.run(20); r.control.step(-1); r.run(5000); CHECK(r.amp.volume == 9); }
  // A louder report than requested, and no confirmation: don't trust either
  { Rig r(96, 55); r.learn(); r.amp.mutedReplies = true; r.control.set(10); r.run(100); r.amp.mutedReplies = false;
    r.amp.say("#4,13,54\r"); r.run(2000); r.amp.highest = 10; r.control.step(-1); r.run(3000); CHECK(r.amp.highest == 10); }
  // Replies to quick taps are not mistaken for someone else's changes
  { Rig r; r.learn(); for (int i = 0; i < 12; i++) { r.control.step(1); r.run(45); } r.run(500); CHECK(r.amp.volume == 42); }
  // The amp refuses to go louder than its own maximum
  { Rig r(96, 40); r.learn(); r.amp.mutedReplies = true; r.control.step(1); r.run(60); r.amp.mutedReplies = false;
    r.amp.turnKnob(40); r.run(3000); CHECK(r.known() == 40); }
}

void testUnknownLevel() {
  { Rig r; r.control.step(1); r.run(2000); CHECK(r.amp.volume == 31); CHECK(r.amp.volumeUps == 0); }
  // Volume Stop isn't answered: find out by nudging the volume down
  { Rig r; r.amp.stopReplies = false; r.control.step(1); r.run(2500);
    CHECK(r.amp.volume >= 28 && r.amp.volume <= 31 && r.amp.highest <= 31);
    CHECK(r.amp.ramp == 0 && r.driver.state().volume == r.amp.volume); }
  { Rig r; r.amp.stopReplies = false; r.amp.losesStops = 3; r.control.step(1); r.run(4000); CHECK(r.amp.losesStops == 0); CHECK(r.amp.ramp == 0); CHECK(r.amp.highest <= 31); }
  { Rig r; r.amp.stopReplies = false; r.amp.losesStops = 3; r.control.step(1);
    for (int i = 0; i < 3000 && r.amp.ramp == 0; i++) r.run(1);
    CHECK(r.amp.ramp == -1); r.run(5000, true); r.run(3000); CHECK(r.amp.ramp == 0); CHECK(r.amp.highest <= 31); }
  { Rig r; r.hold(1, 2000); r.control.holdEnd(); r.run(500);
    CHECK(r.amp.volume > 30 && r.amp.volume < 45); CHECK(r.amp.volumeUps == 0); }
  { Rig r(40, 60); r.control.step(1); r.run(2500); CHECK(r.amp.volume == 40); }
}

void testLimit() {
  { Rig r(40); r.learn();
    r.control.set(96); r.run(300); CHECK(r.amp.volume == 40);
    r.control.step(1); r.run(300); r.hold(1, 3000);
    CHECK(!r.control.sendRaw("#1,13,96")); r.run(300);
    CHECK(!r.control.sendRaw("1,13,96")); r.run(300); CHECK(r.amp.highest == 40);
    r.amp.turnKnob(70); r.run(1500); CHECK(r.amp.volume == 40);
    r.amp.rampReports = true; r.amp.ramp = 1; r.run(3000); CHECK(r.amp.volume == 40 && r.amp.ramp == 0); }
  // Turned up at the amp, which only reports the level at the end
  { Rig r(40); r.learn(); r.amp.ramp = 1; r.amp.say("#4,14,\r"); r.run(1000);
    r.amp.ramp = 0; r.amp.say("#4,16,%02d\r", r.amp.volume); r.run(1500); CHECK(r.amp.volume == 40); }
  // Someone asks for 10 just as the amp reports a level above the limit
  { Rig r(60); r.learn(); r.run(2000); r.amp.turnKnob(70); r.control.set(10); r.run(3000); CHECK(r.amp.volume == 10); }
  { Rig r(60); r.learn(); r.run(2000); r.amp.turnKnob(70); r.run(10); r.control.set(10); r.run(3000); CHECK(r.amp.volume == 10); }
}

void testRawCommands() {
  Rig r; r.learn();
  for (const char* bad : { "#1,14,", "1,14,", "#1,14", "#1,16,\r#1,13,96", "#1,16,#1,14,", "#1,13,960", "#1,13,", "#1,13,9x",
                           "#1,13,-1", "#1,13,97", "#1,13,99", "", "#", "#1,2,0", "#1, 14," })
    CHECK(r.control.sendRaw(bad) != nullptr);
  r.run(500); CHECK(r.amp.got.empty());
  CHECK(!r.control.sendRaw("#1,20,2")); CHECK(!r.control.sendRaw(" 2,03,3,DAB \r")); r.run(200);
  CHECK(r.amp.got.size() == 2 && r.amp.got[0] == "#1,20,2" && r.amp.got[1] == "#2,03,3,DAB");
}

void testQueue() {
  // A full queue refuses commands and says so, but always has room for Volume Stop
  { Rig r; r.learn(); r.driver.volumeDown(); int refused = 0;
    for (int i = 0; i < 40; i++) refused += !r.driver.inputUp();
    CHECK(refused == 26); CHECK(!r.driver.setInputName(1, "DAB")); CHECK(!(r.driver.state().inputNames[0] == "DAB"));
    CHECK(!r.control.set(50)); CHECK(r.known() == 30); CHECK(r.control.sendRaw("#1,13,20") != nullptr);
    CHECK(r.driver.volumeStop()); r.run(2000);
    CHECK(r.amp.got.size() == 16 && r.amp.got.front() == "#1,15," && r.amp.got.back() == "#1,16,"); }
  // Commands keep their order; only a repeated last one is replaced
  { Rig r; r.learn(); r.driver.inputUp(); r.driver.setBalance(8); r.driver.balanceRight(); r.driver.setBalance(9); r.driver.setBalance(10); r.run(500);
    std::vector<std::string> expected = { "#1,09,", "#1,17,08", "#1,18,", "#1,17,10" }; CHECK(r.amp.got == expected); }
  { Rig r; r.learn(); r.driver.setVolume(20); r.driver.volumeDown(); r.driver.volumeStop(); r.driver.setVolume(25); r.run(500);
    CHECK(r.amp.got.size() == 4 && r.amp.volume == 25); }
}

// Findings of the second review
void testConfirmedLevels() {
  // 10 is followed by 55 before it was sent, the 55 is lost, someone turns the amp to 10
  { Rig r; r.learn(); r.driver.inputUp(); r.control.set(10); r.control.set(55); r.amp.losesFrames = 3; r.run(200);
    r.amp.losesFrames = 0; r.amp.turnKnob(10); r.amp.highest = 10; r.run(20); r.control.step(-1); r.run(4000); CHECK(r.amp.highest == 10); }
  { Rig r; r.learn(); r.driver.inputUp(); r.control.set(10); r.control.set(55); while (r.amp.got.empty()) r.run(1);
    r.amp.losesFrames = 1; r.run(60); r.amp.turnKnob(10); r.amp.highest = 10; r.run(20); r.control.step(-1); r.run(4000);
    CHECK(r.amp.highest == 10); }
  // The amp ramps down by hand while a request is waiting for its reply
  { Rig r; r.learn(); r.amp.losesFrames = 1; r.control.set(55); r.run(60); r.amp.say("#4,15,\r"); r.amp.volume = r.amp.highest = 10; r.run(20);
    CHECK(r.known() == -1); r.control.step(-1); r.run(4000); CHECK(r.amp.highest == 10); }
  // The cable is out for just a few seconds
  { Rig r(96, 55); r.learn(); r.run(5500); r.amp.unplugged = true; r.amp.volume = r.amp.highest = 10; r.run(3000); r.amp.unplugged = false; r.run(1000);
    r.control.step(-1); r.run(1000); CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  // The same, while the reply to the regular question is still on its way
  { Rig r(96, 55); r.learn(); r.amp.unplugged = true; r.amp.volume = r.amp.highest = 10; r.run(4500); r.amp.unplugged = false; r.amp.replyDelay = 60;
    r.amp.say("#3,02,1.0\r"); r.run(30); r.control.step(-1); r.run(2000); CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  // The button was released before the level was found out: that counts as a tap
  { Rig r; r.amp.stopReplies = false; r.control.holdStart(1); r.run(100); r.control.holdEnd(); r.run(3000); CHECK(r.amp.volume >= 30 && r.amp.volume <= 31); CHECK(r.amp.highest <= 31); }
  // Two phones: only the one that started the hold can keep it going or stop it
  { Rig r; r.learn(); r.control.holdStart(-1, 1); r.run(100); r.control.holdStart(1, 2);
    for (int i = 0; i < 12; i++) { r.run(250); r.control.holdKeepAlive(1); } CHECK(r.amp.volume <= 36); }
  { Rig r; r.learn(); r.control.holdStart(-1, 1); r.run(400); r.control.holdEnd(2); int at = r.amp.volume; r.run(400); CHECK(r.amp.volume < at);
    r.control.holdEnd(); r.run(100); at = r.amp.volume; r.run(500); CHECK(r.amp.volume == at); }
  // A drag that started from another level does nothing, also if that is found out late
  { Rig r(96, 50); r.learn(); r.control.setFrom(50, 49); r.run(300); CHECK(r.amp.volume == 49);
    r.amp.turnKnob(47); r.amp.highest = 47; r.run(20); r.control.setFrom(49, 48); r.run(3000); CHECK(r.amp.volume == 47); }
  { Rig r(96, 50); r.learn(); r.run(3000); r.amp.volume = r.amp.highest = 10; r.control.setFrom(50, 45); r.run(3000); CHECK(r.amp.volume == 10); }
  // A long drag, with the next change sent before the last one is confirmed
  { Rig r(96, 50); r.learn(); r.amp.replyDelay = 70; for (int v = 49; v >= 40; v--) { r.control.setFrom(v + 1, v); r.run(30); } r.run(1000); CHECK(r.amp.volume == 40); }
  // Changes that had to wait still happen when the queue was full at that moment
  { Rig r; r.learn(); r.amp.replyDelay = 100; r.control.step(1); r.run(10); r.control.step(1); while (r.driver.inputUp()) {}
    r.run(1500); CHECK(r.amp.volume == 32); }
  { Rig r(40); r.learn(); r.run(1500); while (r.driver.inputUp()) {} r.amp.turnKnob(70); r.run(3000); CHECK(r.amp.volume == 40); }
  // The clock moves on in the middle of a loop
  { Rig r; r.learn(); r.amp.mutedReplies = true; r.control.set(40); r.run(60); r.amp.mutedReplies = false; r.driver.onLog([](bool, const char*) { fakeMs++; });
    r.amp.say("#4,13,35\r"); r.run(5); CHECK(r.known() == 40); }
}

// Findings of the third review: the level changes just before a command is sent
void testLastMoment() {
  for (int queued : { 0, 5 }) {
    Rig r(96, 55); r.learn(); for (int i = 0; i < queued; i++) r.driver.inputUp();
    r.control.step(-1); r.amp.turnKnob(10); r.amp.highest = 10; r.run(1500); CHECK(r.amp.highest == 10); CHECK(r.amp.volume == 9); }
  // Between reading the messages of the amp and sending, and half way a message
  { Rig r(96, 55); r.amp.lineSpeed = false; r.learn(); r.control.step(-1); fakeMs += 50; r.driver.loop(); r.amp.turnKnob(10); r.amp.highest = 10; r.control.loop(); r.run(1500);
    CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  { Rig r(96, 55); r.learn(); r.control.step(-1); r.amp.volume = r.amp.highest = 10; r.amp.port.feed("#4,13"); r.run(8); r.amp.port.feed(",10\r"); r.run(1500);
    CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  // A lone '#' of noise doesn't block it for long
  { Rig r; r.learn(); r.amp.port.feed("#"); r.control.step(1); r.run(300); CHECK(r.amp.volume == 31); }
  // The question for the level gets lost, once or twice, but the amp still answers other questions
  for (int lost : { 1, 2, 3 }) {
    Rig r(96, 55); r.learn(); r.run(2500); r.amp.volume = r.amp.highest = 10; r.amp.losesStops = lost; r.control.step(-1); r.run(4000);
    CHECK(r.amp.highest == 10); CHECK(r.amp.ramp == 0); }
  // The amp never answers that question: every tap still works, and starts from the real level
  { Rig r(96, 55); r.amp.stopReplies = false; r.amp.turnKnob(55); r.run(10);
    for (int i = 0; i < 4; i++) { r.run(3000); r.amp.volume = r.amp.highest = 10 + i; r.control.step(i % 2 ? 1 : -1); r.run(2500);
      CHECK(r.amp.highest <= 11 + i); CHECK(abs(r.amp.volume - (10 + i + (i % 2 ? 1 : -1))) <= 1); }
    r.run(3000); int at = r.amp.volume; CHECK(r.known() == at); r.control.setFrom(at, at - 1); r.run(2500); CHECK(r.amp.volume == at - 1); }
  // The limit never makes it louder, whenever it is turned down by hand
  for (bool answers : { true, false }) for (int delay : { 0, 40, 80, 120 }) for (int after = 0; after < 600; after += 7) {
    Rig r(60); r.learn(); r.run(1500); r.amp.stopReplies = answers; r.amp.replyDelay = delay; r.amp.turnKnob(70); r.run(after);
    // Only excusable while the report of the turn is still on its way
    int wrong = 0; const uint32_t turned = fakeMs; r.amp.onSet = [&](int level) { wrong += level > r.amp.volume && fakeMs - turned > (uint32_t)(delay + 1 + r.amp.travelMs()); };
    r.amp.turnKnob(10); r.run(3000); CHECK(wrong == 0); CHECK(delay > 0 || r.amp.lineSpeed || r.amp.volume <= 10);
    CHECK(after > delay + 40 || r.amp.volume <= 10); }  // turned down at once: no reason to interfere
  // A garbled reply to Volume Stop leaves the level uncertain
  { Rig r; r.amp.port.feed("#4,15,\r#4,13,55\r#4,16,bad\r"); r.run(5); CHECK(r.known() == -1); r.control.step(-1); r.run(1000); CHECK(r.amp.volume == 29); }
  // A hold that expired while the ESP32 was busy does nothing any more, also if a late keep-alive comes in
  for (bool late : { false, true }) { Rig r; r.amp.stopReplies = false; r.control.holdStart(1);
    auto keepUntil = [&](size_t frames) { for (int i = 0; i < 2000 && r.amp.got.size() < frames; i++) { r.run(1); r.control.holdKeepAlive(); } };
    keepUntil(2); CHECK(r.amp.got.size() == 2);  // asked twice; without an answer the next thing is to turn it down
    r.run(200); r.run(800, true);
    if (late) r.control.holdKeepAlive(); r.run(3000); CHECK(r.amp.volume == 30); }
}

// On a real 851A 0 mutes, while it reports that as 1. A raw command goes out as it was typed.
void testMuteDirection() {
  Rig r; r.learn();
  auto is = [&](bool muted) { r.run(3000); return r.amp.muted == muted && r.driver.state().mute == (muted ? 1 : 0); };
  r.control.setMute(true); CHECK(is(true)); r.control.setMute(false); CHECK(is(false));
  CHECK(!r.control.sendRaw("#1,12,0")); CHECK(is(true)); CHECK(r.amp.got.back() == "#1,12,0");
  CHECK(!r.control.sendRaw("#1,12,1")); CHECK(is(false)); CHECK(r.amp.got.back() == "#1,12,1");
}

// Findings of the fourth review: unmuting, and an ESP32 that was busy for a while
void testStalls() {
  auto order = [](Rig& r) { std::string s; for (auto& f : r.amp.got) if (f == "#1,12,1") s += "unmute "; else if (f == "#1,12,0") s += "mute "; else if (f.rfind("#1,13,", 0) == 0) s += f.substr(6) + " "; return s; };
  for (int delay : { 0, 120 }) for (int age : { 0, 1000 }) {
    { Rig r(96, 50); r.learn(); r.run(age); r.amp.replyDelay = delay; r.control.setFrom(50, 10); CHECK(r.control.setMute(false)); r.run(1500); CHECK(order(r) == "10 unmute "); }
    { Rig r(96, 50); r.learn(); r.run(age); r.amp.replyDelay = delay; r.control.step(-1); CHECK(!r.control.sendRaw("#1,12,1")); r.run(1500); CHECK(order(r) == "49 unmute "); }
    { Rig r(96, 50); r.learn(); r.run(age); r.amp.replyDelay = delay; r.control.set(10); r.control.setMute(false); r.run(1500); CHECK(order(r) == "10 unmute "); } }
  // Muting never waits, and cancels an unmute that does. Without volume changes nothing waits.
  { Rig r(96, 50); r.learn(); r.run(1000); r.control.setFrom(50, 10); r.control.setMute(false); r.control.setMute(true); r.run(1500); CHECK(order(r) == "mute 10 "); }
  { Rig r; r.learn(); r.control.setMute(false); r.run(60); CHECK(order(r) == "unmute "); }
  // It was already at that level: some amps don't answer that
  { Rig r(96, 50); r.learn(); r.control.set(50); r.amp.mutedReplies = true; r.run(100); r.amp.mutedReplies = false; r.control.setMute(false); r.run(3000); CHECK(order(r) == "50 unmute "); }
  // The change fails: stay muted
  { Rig r(96, 50); r.learn(); r.run(1000); r.amp.volume = 45; r.control.setFrom(50, 10); r.control.setMute(false); r.run(4000); CHECK(order(r) == ""); }
  { Rig r(96, 50); r.learn(); r.amp.losesFrames = 1; r.control.set(10); r.control.setMute(false); r.run(4000); CHECK(order(r) == "10 "); }
  { Rig r(96, 50); r.learn(); r.run(1000); r.amp.unplugged = true; r.control.setFrom(50, 10); r.control.setMute(false); r.run(9000); r.amp.unplugged = false; r.run(9000); CHECK(order(r) == ""); }

  // Old messages that are only read after a stall
  { Rig r(96, 55); r.learn(); r.run(100); r.amp.say("#4,13,55\r"); r.amp.volume = r.amp.highest = 10; r.run(3000, true); r.control.step(-1); r.run(1500);
    CHECK(r.amp.volume == 9); CHECK(r.amp.highest == 10); }
  for (bool answers : { true, false }) { Rig r(60); r.learn(); r.run(1500); r.amp.stopReplies = answers; r.amp.turnKnob(70); r.run(5); r.amp.unplugged = true; r.amp.volume = r.amp.highest = 10;
    r.run(2500, true); r.amp.unplugged = false; r.run(4000); CHECK(r.amp.highest == 10); }
  // Stalled right after turning it down to find out the level: that is stopped anyway
  { Rig r; r.amp.stopReplies = false; r.control.step(1); for (int i = 0; i < 3000 && r.amp.got.size() < 4; i++) r.run(1); CHECK(r.amp.got.back() == "#1,16,"); r.run(3000, true); CHECK(r.amp.volume >= 29); }
  // Released while other commands are waiting
  for (int wait = 0; wait < 1200; wait += 50) { Rig r; r.amp.stopReplies = false; r.control.holdStart(1); for (int i = 0; i < wait; i++) { r.run(1); r.control.holdKeepAlive(); if (i % 100 == 0) r.driver.inputUp(); }
    while (r.driver.inputUp()) {} r.control.holdEnd(); r.run(3000); int sets = 0; for (auto& f : r.amp.got) sets += f.rfind("#1,13,", 0) == 0; CHECK(sets <= std::max(1, wait / 150 + 1)); CHECK(r.amp.volume >= 29); }
  // A refused level leaves an earlier tap alone
  { Rig r; r.learn(); while (r.driver.inputUp()) {} r.control.step(-1); CHECK(!r.control.set(50)); CHECK(r.control.sendRaw("#1,13,50") == VolumeControl::BUSY); r.run(2000); CHECK(r.amp.volume == 29); }
}

// Findings of the full review: how the real amp may differ from the simulated one
void testFullReview() {
  // A step past the limit, taken back by the limiter, leaves nothing behind
  { Rig r(60, 55); r.amp.instantDown = true; r.learn(); r.run(3000); r.amp.turnKnob(61); r.run(4000); CHECK(r.amp.volume == 60);
    r.control.setFrom(60, 50); r.run(1500); CHECK(r.amp.volume == 50);
    r.amp.turnKnob(61); r.run(4000); r.amp.turnKnob(59); r.run(60000); r.amp.highest = 59; r.control.step(-1); r.run(2000); CHECK(r.amp.volume == 58); CHECK(r.amp.highest == 59); }
  // It moves gradually: don't stop it half way, whether it reports the levels in between or not
  for (bool passing : { false, true }) for (bool known : { false, true }) for (int ms : { 10, 30, 50, passing ? 400 : 70 }) for (int to : { 10, 90 }) {
    Rig r(96, to == 10 ? 55 : 30); if (known) r.learn(); r.amp.msPerStep = ms; r.amp.passing = passing; r.control.set(to); r.control.setMute(false); r.run(60000);
    CHECK(r.amp.volume == to); CHECK(r.amp.got.back() == "#1,12,1"); CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,16,") == 0); }
  { Rig r(96, 40); r.learn(); r.amp.msPerStep = 60; for (int i = 0; i < 6; i++) { r.control.step(-1); r.run(150); } r.run(2000); CHECK(r.amp.volume == 34); }
  // A volume change that was dropped keeps the amp muted: by the limiter, and by the knob
  { Rig r(60, 55); r.learn(); r.run(2000); r.amp.turnKnob(70); r.run(30); r.control.setFrom(70, 10); r.control.setMute(false); r.run(4000);
    CHECK(r.amp.volume == 60); CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 0); }
  { Rig r(96, 50); r.learn(); r.amp.replyDelay = 100; r.control.setFrom(50, 45); r.run(20); r.control.setFrom(45, 10); r.control.setMute(false); r.amp.port.feed("#4,13,52\r"); r.run(4000); CHECK(r.amp.volume == 45);
    CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 0); }
  // Too late to do it, for example after the ESP32 was busy
  { Rig r(96, 50); r.learn(); r.run(1000); r.control.setFrom(50, 10); r.control.setMute(false); r.run(4000, true); r.run(3000); CHECK(r.amp.volume == 50);
    CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 0); }
  // At 0, with an amp that then answers nothing about the volume: + still works, a step at a time
  { Rig r(96, 0); r.amp.stopReplies = false; r.amp.silentAtZero = true; r.run(3000);
    for (int i = 0; i < 4; i++) { r.control.step(1); r.run(3500); } CHECK(r.amp.volume >= 1 && r.amp.volume <= 3); CHECK(r.amp.highest <= 3); }
  { Rig r(96, 1); r.amp.stopReplies = false; r.amp.silentAtZero = true; r.amp.turnKnob(0); r.run(5000); r.control.step(1); r.run(4000); CHECK(r.amp.volume == 1); }
  { Rig r(96, 0); r.amp.stopReplies = false; r.amp.silentAtZero = true; r.run(3000); for (int i = 0; i < 4; i++) { r.control.step(-1); r.run(3500); } CHECK(r.amp.volume == 0); }
  // Doesn't say that it goes down, only where it stopped: that is not an answer to Volume Stop alone
  { Rig r(96, 50); r.amp.stopReplies = false; r.amp.tellsStart = false; r.amp.turnKnob(50); r.run(3000); r.amp.got.clear();
    for (int i = 0; i < 8; i++) { r.control.step(-1); r.run(1000); } CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,15,") <= 4); }
  // Nor is someone turning the knob at that moment
  { Rig r(96, 50); r.amp.stopReplies = false; r.run(3000); r.control.step(-1); r.run(100); r.amp.turnKnob(50); r.run(3000); r.amp.got.clear();
    for (int i = 0; i < 8; i++) { r.control.step(-1); r.run(1000); } CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,15,") <= 4); }
  // A command that has to go out now gets its turn, also while others keep coming
  { Rig r; r.learn(); r.control.step(-1); for (int i = 0; i < 400 && r.amp.volume == 30; i++) { while (r.driver.inputUp()) {} r.run(1); } CHECK(r.amp.volume == 29); }
}

// Findings of the second full review
// Two phones, one after the other, and requests that arrive late
void testBetweenCommands() {
  // "−" is not lost when another command follows while the level is still being found out
  for (bool answers : { true, false }) for (int gap = 0; gap < 700; gap += 5) for (int kind : { 0, 1 }) {
    Rig r; r.learn(); r.amp.stopReplies = answers; r.run(3000); r.control.step(-1); r.run(4000); const int at = r.amp.volume; r.run(3000);
    r.control.step(-1); r.run(gap); if (kind) r.control.setMute(true); else for (int i = 0; i < 20; i++) { r.driver.setBass(i); r.run(20); }
    r.run(5000); CHECK(r.amp.volume == at - 1); }
  // A long drag goes on while the level is being found out, also right after a tap
  for (bool answers : { true, false }) for (bool tap : { false, true }) for (int start = 0; start < 300; start += 10) {
    Rig r; r.amp.lineSpeed = true; r.learn(); r.amp.stopReplies = answers; r.run(3000); r.control.step(-1); r.run(3000); r.amp.turnKnob(30); r.run(6000);
    int was = 30, refused = 0; if (tap) { r.control.step(-1); was = 29; r.run(400 + start); }
    for (int ms = 0; ms < 1600; ms++) { if (r.known() < 0) refused++; if (ms % (50 + start / 5) == 0 && was > 10) { refused += r.known() != was; r.control.setFrom(was, was - 1); was--; } r.run(1); }
    r.run(4000); CHECK(refused == 0); CHECK(r.amp.volume == was); }
  // But not when someone else changes the volume meanwhile
  { Rig r; r.learn(); r.amp.stopReplies = false; r.run(3000); r.control.setFrom(30, 29); r.run(100); r.amp.turnKnob(12); r.run(20); CHECK(r.known() == 12); r.run(4000); CHECK(r.amp.volume <= 12); }
  // Nor when the remote starts changing it: then nobody knows the level
  { Rig r; r.learn(); r.run(3000); r.amp.replyDelay = 100; r.control.setFrom(30, 29); r.run(1); r.amp.port.feed("#4,14,\r"); r.run(2); CHECK(r.known() == -1); }
  // A hold whose stop overtook it doesn't start any more. The next one does, and so do those without a number
  { Rig r; r.learn(); r.control.holdEnd(7); r.run(300); r.control.holdStart(1, 7); r.run(4000); CHECK(r.amp.highest == 30);
    r.control.holdStart(1, 8); r.run(400); r.control.holdEnd(8); r.run(1000); CHECK(r.amp.volume > 30); }
  { Rig r; r.learn(); for (int i = 0; i < 2; i++) { const int at = r.amp.volume; r.control.holdStart(1, 0); r.run(400); r.control.holdEnd(0); r.run(1000); CHECK(r.amp.volume > at); } }
}

void testSlowTaps() {
  // However long − or + is pressed, it does something: at least one step, and never the other way
  for (int kind = 0; kind < 4; kind++) for (int direction : { -1, 1 }) for (int ms = 10; ms < 1500; ms += 30) {
    Rig r; r.learn(); r.run(3000); r.amp.replyDelay = kind * 50; if (kind == 3) { r.amp.replyDelay = 0; r.amp.stopReplies = false; }
    r.control.holdStart(direction, 5); for (int i = 1; i <= ms; i++) { r.run(1); if (i % 250 == 0) r.control.holdKeepAlive(5); }
    int sets = 0; for (auto& f : r.amp.got) sets += f.rfind("#1,13,", 0) == 0;
    r.control.holdEnd(5); r.run(r.amp.travelMs()); const int at = r.amp.volume; r.run(4000); const int moved = (r.amp.volume - 30) * direction;
    CHECK(moved >= 1 && moved <= ms / 150 + 2); CHECK(abs(r.amp.volume - at) <= 2);
    if (sets) CHECK(r.amp.volume == at); }  // a hold that has started stops where it is
  // Not for the hold of another phone, nor when the stop comes much too late
  { Rig r; r.learn(); r.run(3000); r.amp.replyDelay = 100; r.control.holdStart(1, 5); r.run(20); r.control.holdEnd(6); r.run(20); CHECK(r.amp.volume == 30); }
  { Rig r; r.amp.stopReplies = false; r.control.holdStart(1, 5); r.run(1000, true); r.control.holdEnd(5); r.run(3000); CHECK(r.amp.volume == 30); }
  // The amp ignores commands for a while, for example when it starts: + must not end up at 1
  for (int gap : { 400, 1000, 1500, 2500 }) { Rig r; r.control.step(1); r.run(5000); const int at = r.amp.volume; r.amp.deaf = true; int lowest = at;
    for (int ms = 0; ms < 9000; ms++) { if (ms == 4000) r.amp.deaf = false; if (ms % gap == 0) r.control.step(1); r.run(1); lowest = std::min(lowest, r.amp.volume); } CHECK(lowest >= at - 1); CHECK(r.amp.volume > at); }
  // The same for longer, or with taps long ago
  for (int deaf = 5000; deaf < 16000; deaf += 700) { Rig r(96, 40); r.control.step(1); r.run(5000); r.amp.deaf = true; int lowest = 41;
    for (int ms = 0; ms < deaf + 6000; ms++) { if (ms == deaf) r.amp.deaf = false; if (ms % 1000 == 0) r.control.step(1); r.run(1); lowest = std::min(lowest, r.amp.volume); } CHECK(lowest >= 40); CHECK(r.amp.volume > 41); }
  // Two changes, and then both the reply to the first and the second change itself get lost: stay muted
  { Rig r(96, 10); r.learn(); r.amp.mutedReplies = true; r.control.set(90); r.run(100); r.amp.losesFrames = 1; r.control.set(10); r.control.setMute(false); r.run(100); r.amp.mutedReplies = false; r.run(12000);
    CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 0); CHECK(r.known() == r.amp.volume); }
  // An amp that says nothing at 0, but once seemed to answer Volume Stop: + must get it out of there
  { Rig r(96, 5); r.amp.instantDown = true; r.amp.stopReplies = false; r.amp.silentAtZero = true; r.control.step(-1); r.run(20); r.amp.say("#4,16,%02d\r", 5); r.run(6000); r.amp.turnKnob(0); r.run(60000);
    for (int i = 0; i < 7; i++) { r.control.step(1); r.run(5000); } CHECK(r.amp.volume >= 1 && r.amp.volume <= 6); }
  // A second large change while the first is under way, on an amp that moves slowly and only reports the end
  { Rig r(96, 10); r.learn(); r.amp.msPerStep = 40; r.amp.passing = false; r.control.set(90); r.run(3000); r.amp.highest = 10; r.control.set(10); r.control.setMute(false); r.run(1600);
    CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 0); r.run(6000); CHECK(std::count(r.amp.got.begin(), r.amp.got.end(), "#1,12,1") == 1); CHECK(r.amp.volume == 10); r.control.step(1); r.run(3000); CHECK(r.amp.volume == 11); }
  // The same level twice, from an amp that says nothing when it is already there: a tap doesn't have to wait long
  { Rig r; r.learn(); r.amp.mutedReplies = true; r.control.set(30); r.run(100); r.control.set(30); r.run(100); r.amp.mutedReplies = false; r.control.step(1); r.run(2500); CHECK(r.amp.volume == 31); }
  // Someone keeps turning it up while the limit pulls it down. Every amp must end at the limit or below
  for (bool answers : { true, false }) for (int perStep : { 0, 20, 60, 90 }) for (int every : { 30, 60, 120, 250 }) for (int steps : { 6, 8, 15 }) {
    Rig r(60, 55); r.learn(); r.amp.stopReplies = answers; r.amp.msPerStep = perStep; for (int i = 0; i < steps; i++) { r.amp.turnKnob(r.amp.volume + 1); r.run(every); } r.run(10000); CHECK(r.amp.volume <= 60); }
  // Someone turns it up while a change is not confirmed: the limit doesn't wait for that change
  for (int perStep : { 0, 40 }) { Rig r(60, 10); r.learn(); r.amp.msPerStep = perStep; if (!perStep) r.amp.losesFrames = 1; r.control.set(50); r.run(100); r.amp.turnKnob(90); r.run(perStep ? 3300 : 2000); CHECK(r.amp.volume <= 60); }
  // The reply to a change is lost, on an amp that can't be asked: the old level isn't shown or used any more
  { Rig r(96, 30); r.learn(); r.amp.stopReplies = false; r.amp.mutedReplies = true; r.control.setFrom(30, 50); r.run(50); r.amp.mutedReplies = false; r.run(60000); CHECK(r.amp.volume == 50 && r.known() == -1); }
  { Rig r(96, 30); r.learn(); r.amp.stopReplies = false; r.amp.mutedReplies = true; r.control.step(-1); r.run(50); r.amp.mutedReplies = false; r.run(10000); r.control.step(1); r.run(5000); CHECK(r.amp.volume <= 30); }
  // The reply to a large change is lost: "quieter" is still done, also as the rest of a drag
  { Rig r(96, 20); r.learn(); r.amp.mutedReplies = true; r.control.set(50); r.run(100); r.amp.mutedReplies = false; r.run(100); r.control.step(-1); r.run(5000); CHECK(r.amp.volume == 49); }
  { Rig r(96, 90); r.learn(); r.amp.mutedReplies = true; r.control.setFrom(90, 20); r.run(100); r.amp.mutedReplies = false; r.control.setFrom(20, 15); r.run(9000); CHECK(r.amp.volume == 15); }
}

// Findings of the sixth review
void testSixthReview() {
  // Asked to mute and then for louder, while other commands are waiting: it is never loud before it is muted
  for (int queued : { 0, 1, 2, 5, 10 }) for (int kind = 0; kind < 3; kind++) { Rig r(96, 10); r.learn(); r.run(100); for (int i = 0; i < queued; i++) r.driver.inputUp();
    r.control.setMute(true); r.run(5); if (kind == 0) r.control.setFrom(10, 55); else if (kind == 1) r.control.step(1); else r.control.holdStart(1, 1);
    int loud = 0; for (int i = 0; i < 2000; i++) { r.run(1); r.control.holdKeepAlive(1); loud += !r.amp.muted && r.amp.volume > 10; } CHECK(loud == 0);
    CHECK(kind == 0 ? r.amp.volume == 55 : kind == 1 ? r.amp.volume == 11 : r.amp.volume > 11); }
  // Quieter doesn't wait for that
  { Rig r(96, 50); r.learn(); r.run(100); for (int i = 0; i < 5; i++) r.driver.inputUp(); r.control.setMute(true); r.control.step(-1); r.run(60); CHECK(r.amp.volume == 49 && !r.amp.muted); r.run(500); CHECK(r.amp.muted); }
  // Unmuted while - is held down: only after it was released, or when the phone is gone
  for (int delay : { 0, 120 }) for (int age : { 0, 1000 }) for (bool gone : { false, true }) { Rig r(96, 50); r.learn(); r.control.setMute(true); r.run(100 + age); r.amp.replyDelay = delay;
    r.control.holdStart(-1, 1); r.run(30); CHECK(r.control.setMute(false)); for (int i = 0; i < 8; i++) { r.run(150); r.control.holdKeepAlive(1); } CHECK(r.amp.muted); const int at = r.amp.volume; CHECK(at < 48);
    if (!gone) r.control.holdEnd(1); r.run(3000); CHECK(!r.amp.muted); CHECK(r.amp.volume <= at); }
  // Released before the first step, and muted again in the meantime
  { Rig r(96, 50); r.learn(); r.control.setMute(true); r.run(1000); r.amp.replyDelay = 120; r.control.holdStart(-1, 1); r.control.setMute(false); r.run(20); r.control.holdEnd(1); r.run(60); CHECK(r.amp.muted); r.run(2000); CHECK(!r.amp.muted && r.amp.volume == 49); }
  { Rig r(96, 50); r.learn(); r.control.setMute(true); r.run(100); r.control.holdStart(-1, 1); r.run(30); r.control.setMute(false); r.control.setMute(true); r.control.holdEnd(1); r.run(3000); CHECK(r.amp.muted); }
  // Half a message from before the ESP32 was busy doesn't make the level new
  { Rig r(96, 55); r.amp.lineSpeed = false; r.learn(); r.run(1000); r.amp.port.feed("#4,13,55"); r.amp.volume = 10; r.run(3000, true); r.driver.loop(); r.control.loop(); r.amp.port.feed("\r"); r.run(1);
    r.amp.highest = 10; r.control.step(-1); r.run(3000); CHECK(r.amp.volume == 9 && r.amp.highest == 10); }
  // Several holds were stopped before their start came in, on a bad connection
  { Rig r; r.learn(); for (int id = 7; id < 11; id++) r.control.holdEnd(id); for (int id = 7; id < 11; id++) { r.control.holdStart(1, id); r.run(1000); } CHECK(r.amp.highest == 30);
    r.control.holdStart(1, 11); r.run(400); r.control.holdEnd(11); r.run(500); CHECK(r.amp.volume > 30); }
}

// Whatever happens at the amp, to the cable and on the phones, the volume never jumps up.
// Without faults, no command may be louder than the amp really is at that very moment (or a
// few steps louder, when someone asks for louder). With faults, the amp may have
// been changed unnoticed since its last report, but that is never long ago.
void testAnything() {
  int commands[2] = {}, jumps = 0, wentUp = 0;
  for (int seed = 0; seed < 480; seed++) {
    std::mt19937 random(seed);
    auto chance = [&](int oneIn) { return random() % oneIn == 0; };
    const bool faults = seed % 2, onlyQuieter = seed / 2 % 2, sets = seed % 5 == 0;
    Rig r(seed % 3 ? 96 : 60, 5 + random() % 50);
    r.amp.msPerStep = seed % 11 == 0 ? 10 + random() % 60 : 0; r.amp.passing = seed % 2;
    r.amp.stopReplies = seed % 7 != 0;
    const int delay = seed % 4 < 2 ? 0 : random() % 120;  // the amp may take some time to answer
    const size_t unnoticed = r.amp.travelMs() + (!faults ? delay + 1 : (r.amp.stopReplies ? 700 : 2200) + delay);
    // Up to 3 taps, and undoing the step down that was needed to find out the level
    const int louder = (onlyQuieter ? 0 : 3) + (r.amp.stopReplies ? 0 : 1);
    std::map<int, uint32_t> asked;  // level -> when; it may have to wait in the queue, and for a stall
    std::deque<int> recent(1, r.amp.volume);  // real levels of the last moments
    r.amp.replyDelay = delay;
    r.driver.volumeStop(); r.run(400); r.amp.got.clear();
    r.amp.onSet = [&](int level) {
      recent.push_back(r.amp.volume);
      const int most = *std::max_element(recent.begin(), recent.end());
      commands[faults]++;
      if (level > most + louder && !(asked.count(level) && fakeMs - asked[level] < 5000)) {
        if (!jumps++) printf("seed %d: %d -> %d, asked for %d ms ago\n", seed, r.amp.volume, level, asked.count(level) ? int(fakeMs - asked[level]) : -1); }
    };
    auto atTheAmp = [&] {
      if (chance(300)) { r.amp.turnKnob(random() % 97); recent.push_back(r.amp.volume); }
      if (chance(500)) { r.amp.ramp = chance(2) ? 1 : -1; r.amp.say(r.amp.ramp > 0 ? "#4,14,\r" : "#4,15,\r"); }
      if (r.amp.ramp && chance(50)) { r.amp.ramp = 0; r.amp.say("#4,16,%02d\r", r.amp.volume); }
    };
    int stalled = 0;
    for (int ms = 0; ms < 30000; ms++) {
      if (ms % 10 == 0) {
        atTheAmp();
        if (faults) {
          if (chance(400)) r.amp.volume = random() % 97;  // changed, but the report was lost
          if (chance(400)) r.amp.unplugged = !r.amp.unplugged;
          if (r.amp.unplugged && chance(200)) r.amp.unplugged = false;
          if (chance(300)) r.amp.mutedReplies = !r.amp.mutedReplies;
          if (r.amp.mutedReplies && chance(100)) r.amp.mutedReplies = false;
          if (chance(200)) r.amp.losesFrames = 1 + random() % 3;
          if (chance(200)) r.amp.losesStops = 1 + random() % 3;
          if (chance(300)) r.amp.port.feed(chance(2) ? "#4,16,bad\r" : "#4,1");
        }
        if (chance(60)) r.control.step(onlyQuieter || chance(2) ? -1 : 1);
        if (chance(150)) { const int direction = onlyQuieter || chance(2) ? -1 : 1, phone = 1 + random() % 2; r.control.holdStart(direction, phone); }
        if (chance(20)) r.control.holdKeepAlive(1 + random() % 2);
        if (chance(100)) r.control.holdEnd(1 + random() % 2);
        if (chance(80) && r.known() > 3) r.control.setFrom(r.known(), r.known() - random() % 3);
        if (sets && chance(300)) { const int level = random() % 97; asked[level < 60 || seed % 3 ? level : 60] = fakeMs; r.control.set(level); }
        if (chance(300)) r.driver.requestVersions();
        if (chance(500)) while (r.driver.inputUp()) {}
        if (chance(300)) r.control.setMute(chance(2));
        if (chance(1000)) stalled = 50 + random() % 3000;  // the ESP32 is busy with something else
      }
      recent.push_back(r.amp.volume);
      while (recent.size() > unnoticed) recent.pop_front();
      const int before = r.amp.volume;
      fakeMs++; r.amp.tick();
      if (stalled > 0) { stalled--; continue; }
      r.driver.loop();
      if (ms % 10 == 5) atTheAmp();  // also right before a decision
      r.control.loop();
      if (r.amp.volume > before && !r.amp.ramp) wentUp++;
    }
  }
  CHECK(jumps == 0); CHECK(commands[0] > 3000 && commands[1] > 3000); CHECK(wentUp > 100);
}

int inputs = 0, lastBalanced = -1;
int logged = 0;

void testReplies() {
  { Rig r; r.amp.say("#4,13,42  \r"); r.run(15); CHECK(r.known() == 42); r.amp.say("# \r"); r.run(15); CHECK(r.known() == 42); }  // padded with spaces
  inputs = logged = 0;
  { Rig r; r.learn(); r.amp.port.feed("#4,13,999\r#4,13,\r#4,13,3x\r#4,13\r#4,16,\r"); r.run(5); CHECK(r.driver.state().volume == 30); }
  // Noise is no sign of life
  { Rig r; for (const char* noise : { "#\r", "#zz\r", "#4\r", "#4,x\r", "#1,13,20\r", "#9,01,\r", "\xff\xfe\r",
                                                "#4,13,bad\r", "#4,99,\r", "#4,12,x\r", "#4,03,zz\r", "#3,02,\r", "#3,03,9,A\r", "#5,77,\r" }) r.amp.port.feed(noise);
    r.driver.loop(); CHECK(r.driver.state().lastRxMs == 0);
    r.amp.port.feed("#4,12,1\r"); r.driver.loop(); CHECK(r.driver.state().lastRxMs != 0); }
  // The age of a message is right at every moment, and stays old after the clock wraps
  { Rig r; int wrong = 0;
    for (int i = 0; i < 300; i++) { r.amp.port.feed("#4,12,1\r"); fakeMs += 1 + i % 3; r.driver.loop(); if (fakeMs - r.driver.state().lastRxMs > 10) wrong++; }
    CHECK(wrong == 0);
    r.amp.unplugged = true; r.amp.port.feed("#5,01,\r"); r.driver.loop();
    for (int i = 0; i < 120; i++) { fakeMs += 12u * 3600 * 1000; r.driver.loop(); }
    CHECK(fakeMs - r.driver.state().lastRxMs >= 86000000u); CHECK(fakeMs - r.driver.state().lastErrorMs >= 86000000u); }
  // Every reported input is passed on, also when two arrive together
  { Rig r; r.driver.onInput([](int input, bool balanced) { inputs = inputs * 10 + input; if (input == 1) lastBalanced = balanced; });
    r.amp.port.feed("#4,01,1\r#4,03,\r"); r.driver.loop(); CHECK(inputs == 13); CHECK(lastBalanced == 1); }
  // The regular check of the connection stays out of the log, a requested one doesn't
  { Rig r; r.run(200); r.driver.onLog([](bool, const char*) { logged++; }); r.run(30000); CHECK(logged == 0);
    r.driver.requestVersions(); r.run(300); CHECK(logged == 3); }
  // Stop at start-up, after a frame that was cut off
  { Rig r; r.amp.ramp = 1; r.amp.port.out = "#1,1"; r.driver.stopNow(); for (int i = 0; i < 20; i++) { fakeMs++; r.amp.tick(); } CHECK(r.amp.ramp == 0); }
}

int main() {
  for (bool realistic : { false, true }) {
  Amp::realistic = realistic;
  testTapsAndHolds();
  testLostConnection();
  testChangesElsewhere();
  testUnknownLevel();
  testLimit();
  testRawCommands();
  testQueue();
  testConfirmedLevels();
  testLastMoment();
  testMuteDirection();
  testStalls();
  testFullReview();
  testBetweenCommands();
  testSlowTaps();
  testSixthReview();
  testReplies();
  }
  testAnything();
  return finish("volume and driver");
}
